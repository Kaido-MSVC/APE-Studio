// ape-core 單元測試：JSON writer、平行工作數規劃、取消與暫存檔清理、
// 檔案身分與來源保護（0.1.1 第 1 項）、與 SDK 一致的檔名分類與 UTF-8 解碼（0.1.1 第 5 項）。
// 用法：core_tests <工作資料夾> <輸入 WAV（建議 30 秒以上，讓取消來得及發生）>

#include "ape/batch.h"
#include "ape/core.h"
#include "ape/json.h"
#include "ape/tag.h"
#include "internal.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <filesystem>
#include <memory>
#include <print>
#include <stop_token>
#include <string>
#include <string_view>

namespace fs = std::filesystem;

namespace {

int g_failures = 0;

void check(bool condition, std::string_view what)
{
    if (!condition) {
        ++g_failures;
        std::println(stderr, "FAIL：{}", what);
    } else {
        std::println("ok    {}", what);
    }
}

bool has_temp_files(const fs::path& dir)
{
    for (const auto& entry : fs::directory_iterator(dir)) {
        if (entry.path().filename().native().find(L".apestudio-") != std::wstring::npos)
            return true;
    }
    return false;
}

void test_json()
{
    ape::JsonWriter json(0);
    json.begin_object()
        .field("s", "a\"b\\c\n\x01中")
        .field("d", 0.5)
        .field("n", -3)
        .field("b", true)
        .key("z").null()
        .key("a").begin_array().value(1).value(2).end_array()
        .key("e").begin_object().end_object()
        .end_object();
    check(json.str() == "{\"s\":\"a\\\"b\\\\c\\n\\u0001中\",\"d\":0.5,\"n\":-3,\"b\":true,\"z\":null,\"a\":[1,2],\"e\":{}}",
          "JSON 跳脫與結構");
}

void test_jobs()
{
    check(ape::plan_parallel_jobs(0, 4, 16) == 4, "自動平行數：16 處理器 × 4 執行緒 = 4");
    check(ape::plan_parallel_jobs(10, 4, 16) == 4, "要求 10 個平行工作時依總上限降為 4");
    check(ape::plan_parallel_jobs(2, 1, 16) == 2, "要求 2 個平行工作時維持 2");
    check(ape::plan_parallel_jobs(0, 32, 8) == 1, "執行緒數超過處理器數時至少 1 個工作");

    std::atomic<int> count{0};
    ape::run_batch(20, 4, {}, [&](std::size_t) { ++count; });
    check(count == 20, "run_batch 處理全部 20 個工作");

    std::stop_source stop;
    stop.request_stop();
    const auto started = ape::run_batch(20, 4, stop.get_token(), [](std::size_t) {});
    check(started == 0, "已取消時 run_batch 不開始任何工作");
}

void test_audio_extent()
{
    constexpr std::uint64_t gib = 1024ULL * 1024 * 1024;
    constexpr auto max_position = (std::numeric_limits<std::int64_t>::max)();
    const auto end = ape::detail::checked_audio_end;
    check(end(1024, 2 * gib) == static_cast<std::int64_t>(2 * gib + 1024), "APE 位移計算跨 2 GiB");
    check(end(1024, 4 * gib) == static_cast<std::int64_t>(4 * gib + 1024), "APE 位移計算跨 4 GiB");
    check(end(max_position - 1, 1) == max_position && !end(max_position, 1), "APE 位移遵守帶正負號的 64 位元上限");
}

void test_cancel(const fs::path& dir, const fs::path& input)
{
    const fs::path output = dir / L"取消測試.ape";
    std::stop_source stop;
    ape::RunOptions options;
    options.stop = stop.get_token();
    options.progress = [&](double) { stop.request_stop(); };  // 第一次回報進度就取消

    const auto result = ape::encode_file(input, output, ape::CompressionLevel::insane,
                                         ape::OverwritePolicy::fail, options);
    check(result.status == ape::Status::cancelled, "編碼中途取消回報 cancelled");
    check(!fs::exists(output), "取消後沒有留下輸出檔");
    check(!has_temp_files(dir), "取消後沒有留下暫存檔");

    std::stop_source stopped;
    stopped.request_stop();
    ape::RunOptions pre;
    pre.stop = stopped.get_token();
    const auto early = ape::encode_file(input, output, ape::CompressionLevel::normal, ape::OverwritePolicy::fail, pre);
    check(early.status == ape::Status::cancelled && !fs::exists(output), "開始前已取消時不建立檔案");
}

void test_same_file(const fs::path& input)
{
    const auto result = ape::encode_file(input, input, ape::CompressionLevel::normal,
                                         ape::OverwritePolicy::overwrite, {});
    check(result.status == ape::Status::failed && result.error && result.error->id == "output_same_as_input",
          "輸出與輸入相同時拒絕（即使是 overwrite）");
    check(fs::exists(input) && fs::file_size(input) > 0, "來源檔未被破壞");
}

// --- 0.1.1 第 1 項：檔案身分涵蓋各種別名，輸出指到任何來源時一律拒絕 -------------------------

void test_file_identity(const fs::path& dir, const fs::path& wav)
{
    const fs::path base = dir / L"identity";
    fs::create_directories(base / L"real");
    const fs::path original = base / L"real" / L"Source File Long Name.ape";
    const auto encoded = ape::encode_file(wav, original, ape::CompressionLevel::fast, ape::OverwritePolicy::overwrite, {});
    check(encoded.status == ape::Status::ok, "第1項：準備來源 APE");
    const auto size = fs::file_size(original);

    std::vector<std::pair<std::string, fs::path>> aliases;
    // 大小寫差異
    std::wstring upper = original.native();
    CharUpperBuffW(upper.data(), static_cast<DWORD>(upper.size()));
    aliases.emplace_back("大小寫不同", upper);
    // \\?\ 字首
    aliases.emplace_back("\\\\?\\ 字首", fs::path(L"\\\\?\\" + fs::absolute(original).native()));
    // 硬連結
    const fs::path hard = base / L"hardlink.ape";
    fs::remove(hard);
    if (CreateHardLinkW(hard.c_str(), original.c_str(), nullptr))
        aliases.emplace_back("硬連結", hard);
    else
        check(false, "第1項：建立硬連結");
    // junction（不需要系統管理員權限）
    const fs::path junction = base / L"junction";
    if (!fs::exists(junction)) {
        const std::wstring command = std::format(L"cmd /c mklink /J \"{}\" \"{}\" >nul", junction.native(), (base / L"real").native());
        _wsystem(command.c_str());
    }
    if (fs::exists(junction / original.filename()))
        aliases.emplace_back("junction", junction / original.filename());
    else
        check(false, "第1項：建立 junction");
    // 8.3 短檔名（磁碟區停用 8.3 時略過）
    wchar_t short_name[MAX_PATH]{};
    if (GetShortPathNameW(original.c_str(), short_name, MAX_PATH) > 0 && fs::path(short_name) != original)
        aliases.emplace_back("8.3 短檔名", fs::path(short_name));
    else
        std::println("略過  第1項：此磁碟區沒有 8.3 短檔名");

    ape::SourceSet sources;
    sources.add(original);
    const auto id = ape::file_id(original);
    for (const auto& [what, alias] : aliases) {
        check(ape::file_id(alias) == id && sources.contains(alias), std::format("第1項：{} 視為同一個來源檔", what));
    }
    const fs::path other = base / L"other.ape";
    fs::copy_file(original, other, fs::copy_options::overwrite_existing);
    check(!sources.contains(other), "第1項：內容相同的另一個檔案不是來源");

    // 批次：輸出指到另一個來源（經由各種別名）時，即使 overwrite 也拒絕，來源不變
    auto shared = std::make_shared<ape::SourceSet>(sources);
    shared->add(wav);
    ape::RunOptions options;
    options.sources = shared;
    for (const auto& [what, alias] : aliases) {
        const auto result = ape::encode_file(wav, alias, ape::CompressionLevel::fast, ape::OverwritePolicy::overwrite, options);
        check(result.status == ape::Status::failed && result.error && result.error->id == "output_is_source" &&
                  fs::file_size(original) == size,
              std::format("第1項：encode 輸出為來源的{}時拒絕，來源未變", what));
    }
    const auto converted = ape::convert_file(other, upper, ape::CompressionLevel::high, ape::OverwritePolicy::overwrite, options);
    check(converted.status == ape::Status::failed && converted.error && converted.error->id == "output_is_source",
          "第1項：convert 輸出為同批次另一個來源時拒絕");
    // 封面／CUE 匯出（write_file）
    const std::vector<unsigned char> bytes{1, 2, 3};
    for (const auto& [what, alias] : aliases) {
        const auto result = ape::write_file(alias, bytes, ape::OverwritePolicy::overwrite, &sources);
        check(result.status == ape::Status::failed && result.error && result.error->id == "output_is_source" &&
                  fs::file_size(original) == size,
              std::format("第1項：匯出到來源的{}時拒絕", what));
    }
    const auto ok = ape::write_file(base / L"export.bin", bytes, ape::OverwritePolicy::overwrite, &sources);
    check(ok.status == ape::Status::ok, "第1項：匯出到其他位置照常寫入");
}

// --- 0.1.1 第 5 項：與 SDK 一致的檔名分類與 UTF-8 解碼 --------------------------------------

void test_sdk_rules()
{
    using K = ape::SdkFileKind;
    check(ape::sdk_file_kind(L"C:\\x\\.apl") == K::apl, "第5項：檔名 \".apl\" 與 SDK 一樣視為 APL（std::filesystem 視為沒有副檔名）");
    check(ape::sdk_file_kind(L"C:\\x\\a.APL") == K::apl, "第5項：.APL 大小寫不拘");
    check(ape::sdk_file_kind(L"C:\\dir.apl\\file") == K::other, "第5項：資料夾名稱的 .apl 不算（SDK 比對到字串結尾）");
    check(ape::sdk_file_kind(L"C:\\x\\a.apl.") == K::other, "第5項：結尾多一個點時 SDK 不視為 APL");
    check(ape::sdk_file_kind(L".ape") == K::ape && ape::sdk_file_kind(L"a.MAC") == K::ape, "第5項：.ape／.mac 與 SDK 一致");
    check(!ape::is_apl_path(L"C:\\x\\a.apl2"), "第5項：.apl2 不是 APL");

    check(ape::sdk_utf8_to_wide("\xC1\x9C") == L"\\", "第5項：SDK 把過長編碼 C1 9C 解成反斜線");
    check(ape::sdk_utf8_to_wide("\xC3\x41") == L"\u00C1", "第5項：SDK 不檢查延續位元組（C3 41 → U+00C1）");
    check(ape::sdk_utf8_to_wide("A\xF0\x9F\x98\x80") == L"A?", "第5項：BMP 以外的字元被 SDK 改成 ?");
    check(ape::sdk_utf8_to_wide("\xE4\xB8\xAD a") == L"\u4E2D a", "第5項：正常 UTF-8 與標準解碼相同");
    check(ape::sdk_utf8_to_wide("ab\xE4") == L"ab", "第5項：結尾不完整的字元被 SDK 捨棄");
}

} // namespace

int wmain(int argc, wchar_t** argv)
{
    if (argc != 3) {
        std::println(stderr, "用法：core_tests <工作資料夾> <輸入 WAV>");
        return 2;
    }
    const fs::path dir(argv[1]);
    const fs::path input(argv[2]);

    test_json();
    test_jobs();
    test_audio_extent();
    test_cancel(dir, input);
    test_same_file(input);
    test_file_identity(dir, input);
    test_sdk_rules();

    std::println("{}", g_failures == 0 ? "全部通過" : "有失敗項目");
    return g_failures == 0 ? 0 : 1;
}
