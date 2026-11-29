// ape-core 單元測試：JSON writer、平行工作數規劃、取消與暫存檔清理。
// 用法：core_tests <工作資料夾> <輸入 WAV（建議 30 秒以上，讓取消來得及發生）>

#include "ape/batch.h"
#include "ape/core.h"
#include "ape/json.h"

#include <atomic>
#include <cstdio>
#include <filesystem>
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
    test_cancel(dir, input);
    test_same_file(input);

    std::println("{}", g_failures == 0 ? "全部通過" : "有失敗項目");
    return g_failures == 0 ? 0 : 1;
}
