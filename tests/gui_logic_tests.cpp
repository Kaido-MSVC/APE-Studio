// GUI 的資料處理單元測試（不需要 Slint 或桌面）：
//   - 標籤編輯器只送出實際變更的欄位，未編輯的欄位保留原始值（0.1.1 第 2 項）
//   - 背景匯入／儲存的結果只套用到發起時的文件（0.1.1 第 3 項）
//   - 封面預覽的尺寸上限與縮圖失敗處理（0.1.1 第 8 項；含惡意 PNG）
//
// 用法：gui_logic_tests <工作資料夾> <APE 範例檔（任何可寫入標籤的 3.98 以後格式）>

#include "../ape-gui/src/cover_image.h"
#include "../ape-gui/src/tag_edit.h"

#include "ape/core.h"
#include "ape/tag.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <filesystem>
#include <format>
#include <fstream>
#include <optional>
#include <print>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
using Microsoft::WRL::ComPtr;
using namespace ape_gui;

namespace {

int g_failures = 0;

void check(bool condition, std::string_view what)
{
    if (!condition) {
        ++g_failures;
        std::println("FAIL  {}", what);
    } else {
        std::println("ok    {}", what);
    }
}

const ape::TagField* field(const ape::TagInfo& info, std::string_view name)
{
    for (const auto& f : info.fields) {
        if (f.name == name)
            return &f;
    }
    return nullptr;
}

std::vector<std::string> values_of(const ape::TagInfo& info, std::string_view name)
{
    const auto* f = field(info, name);
    return f ? f->values : std::vector<std::string>{};
}

// --- 第 2 項：只送出實際變更的欄位 ---------------------------------------------

void test_tag_edit(const fs::path& work, const fs::path& sample)
{
    const fs::path file = work / L"第2項 未編輯欄位.ape";
    fs::copy_file(sample, file, fs::copy_options::overwrite_existing);

    // 分號、前後空白、NUL 分隔的多值與空值：畫面文字無法無損表示這些值
    const std::vector<std::string> title{" Lead space; semi "};
    const std::vector<std::string> artist{"AC;DC", "  padded  "};
    const std::vector<std::string> genre{"Rock", "", "Pop"};
    ape::TagEdit setup;
    setup.set_text = {{"Title", title}, {"Artist", artist}, {"Genre", genre}, {"Album", {"Plain"}}};
    check(ape::write_tags(file, setup).has_value(), "第2項：準備含分號、空白與多值的欄位");
    auto info = ape::read_tags(file);
    check(info && values_of(*info, "Title") == title && values_of(*info, "Artist") == artist &&
              values_of(*info, "Genre") == genre,
          "第2項：ape-core 讀回原始值（含 NUL 分隔的空值）");
    if (!info)
        return;

    // 重現 0.1.0 的行為：畫面文字以「; 」連接後再拆開，與原始值不同
    check(split_display_values(join_display_values(title)) != title &&
              split_display_values(join_display_values(artist)) != artist &&
              split_display_values(join_display_values(genre)) != genre,
          "第2項重現：0.1.0 的「連接→拆開」會改變這三個欄位（分號拆成多值、空白與空值消失）");

    // 只改封面：TagEdit 不得包含任何文字欄位
    auto rows = rows_from_tags(*info);
    PendingCovers covers;
    std::vector<unsigned char> cover{'.', 'p', 'n', 'g', 0, 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A, 1, 2, 3};
    covers[std::string(ape::kCoverFront)] = cover;
    auto edit = build_tag_edit(*info, rows, covers, {}, false);
    check(edit.set_text.empty() && edit.remove.empty() && edit.set_binary.size() == 1 && !edit.clear,
          "第2項：只改封面時只送出封面，不送出未編輯的文字欄位");
    check(ape::write_tags(file, edit).has_value(), "第2項：儲存封面");
    info = ape::read_tags(file);
    check(info && values_of(*info, "Title") == title && values_of(*info, "Artist") == artist &&
              values_of(*info, "Genre") == genre && values_of(*info, "Album") == std::vector<std::string>{"Plain"} &&
              field(*info, std::string(ape::kCoverFront)) != nullptr,
          "第2項：儲存後未編輯欄位逐值相同，封面已寫入");
    if (!info)
        return;

    // 只改一欄：只有該欄位被送出
    rows = rows_from_tags(*info);
    for (auto& row : rows) {
        if (row.name == "Album")
            row.value = "New; Album";
    }
    edit = build_tag_edit(*info, rows, {}, {}, false);
    check(edit.set_text.size() == 1 && edit.set_text[0].name == "Album" &&
              edit.set_text[0].values == std::vector<std::string>{"New", "Album"} && edit.remove.empty(),
          "第2項：只改 Album 時只送出 Album（使用者輸入的分號照畫面規則拆成多值）");
    check(ape::write_tags(file, edit).has_value(), "第2項：儲存 Album");
    info = ape::read_tags(file);
    check(info && values_of(*info, "Title") == title && values_of(*info, "Artist") == artist &&
              values_of(*info, "Genre") == genre,
          "第2項：修改其他欄位後，Title／Artist／Genre 仍為原始值");
    if (!info)
        return;

    // 改名但值未變：沿用原始值，不經過畫面文字
    rows = rows_from_tags(*info);
    for (auto& row : rows) {
        if (row.name == "Genre")
            row.name = "Style";
    }
    edit = build_tag_edit(*info, rows, {}, {}, false);
    const bool renamed_ok = edit.set_text.size() == 1 && edit.set_text[0].name == "Style" &&
                            edit.set_text[0].values == genre && edit.remove == std::vector<std::string>{"Genre"};
    check(renamed_ok, "第2項：改名但值未變時，新名稱沿用原始的多值（含空值）");

    // 標籤損毀時（只能整個重寫）：未編輯的欄位以原始值寫回
    ape::TagInfo corrupt = *info;
    corrupt.corrupt = true;
    rows = rows_from_tags(corrupt);
    edit = build_tag_edit(corrupt, rows, {}, {}, false);
    const auto it = std::ranges::find_if(edit.set_text, [](const auto& t) { return t.name == "Artist"; });
    check(edit.clear && it != edit.set_text.end() && it->values == artist,
          "第2項：標籤損毀而整個重寫時，未編輯欄位以原始值寫回");
}

// --- 顯示順序與「已變更」判定（0.1.1 驗收時的介面修正） ------------------------------

std::vector<std::string> names_in(const std::vector<TagRowState>& rows, const std::vector<std::size_t>& order)
{
    std::vector<std::string> names;
    for (const auto i : order)
        names.push_back(rows[i].name);
    return names;
}

void test_display_order(const fs::path& work, const fs::path& sample)
{
    const fs::path file = work / L"顯示順序.ape";
    fs::copy_file(sample, file, fs::copy_options::overwrite_existing);
    ape::TagEdit setup;
    setup.set_text = {{"Zeta", {"z"}},      {"Genre", {"Rock"}}, {"artist", {"A"}},   {"custom b", {"b"}},
                      {"Title", {"T"}},     {"Custom A", {"a"}}, {"Year", {"2026"}}, {"Album Artist", {"AA"}},
                      {"Comment", {"note"}}};
    check(ape::write_tags(file, setup).has_value(), "顯示順序：準備欄位");
    const auto info = ape::read_tags(file);
    if (!info)
        return;
    const auto rows = rows_from_tags(*info);
    std::vector<std::string> file_order;
    for (const auto& row : rows)
        file_order.push_back(row.name);

    const auto order = display_order(rows);
    const std::vector<std::string> expected{"Title", "artist", "Album Artist", "Year", "Genre",
                                            "Comment", "Custom A", "custom b", "Zeta"};
    check(names_in(rows, order) == expected,
          "顯示順序：Title、Artist、Album Artist、Year、Genre、Comment 等標準欄位在前，其他依名稱排序（不分大小寫）");
    std::vector<std::string> after;
    for (const auto& row : rows)
        after.push_back(row.name);
    check(after == file_order, "顯示順序：只產生對照表，rows 仍是檔案中的順序");

    // 沒有編輯：不算已變更、不送出任何欄位
    check(!has_changes(*info, rows, {}, {}), "已變更判定：剛載入的檔案不算已變更");
    const auto untouched = build_tag_edit(*info, rows, {}, {}, false);
    check(untouched.set_text.empty() && untouched.remove.empty() && untouched.set_binary.empty(),
          "已變更判定：沒有編輯時 TagEdit 為空，檔案不會被改寫");

    // 經由顯示位置編輯：改到的是 rows 中正確的那一列，TagEdit 與直接編輯完全相同
    auto via_display = rows;
    via_display[order[0]].value = "New Title";  // 畫面第 1 列（Title）
    auto direct = rows;
    for (auto& row : direct) {
        if (row.name == "Title")
            row.value = "New Title";
    }
    const auto a = build_tag_edit(*info, via_display, {}, {}, false);
    const auto b = build_tag_edit(*info, direct, {}, {}, false);
    check(a.set_text.size() == 1 && a.set_text[0].name == "Title" && b.set_text.size() == 1 &&
              a.set_text[0].values == b.set_text[0].values,
          "顯示順序：經畫面位置編輯 Title，送出的內容與直接編輯相同（排序不影響存檔）");
    check(has_changes(*info, via_display, {}, {}), "已變更判定：改了值就是已變更");

    auto reverted = via_display;
    reverted[order[0]].value = rows[order[0]].value;
    check(!has_changes(*info, reverted, {}, {}), "已變更判定：改了又改回原值，不算已變更");

    auto added = rows;
    added.push_back(TagRowState{});
    check(!has_changes(*info, added, {}, {}), "已變更判定：新增空白列不算已變更");
    added.back().name = "New Field";
    check(!has_changes(*info, added, {}, {}), "已變更判定：新列只有名稱、沒有值時不算已變更（存檔不會有效果）");
    added.back().value = "x";
    check(has_changes(*info, added, {}, {}), "已變更判定：新列有名稱與值就是已變更");

    PendingCovers remove_missing;
    remove_missing[std::string(ape::kCoverFront)] = std::nullopt;
    check(!has_changes(*info, rows, remove_missing, {}), "已變更判定：刪除檔案中不存在的封面不算已變更");

    // 損毀的標籤：剛載入時同樣不算已變更（存檔時才整個重寫）
    ape::TagInfo corrupt = *info;
    corrupt.corrupt = true;
    check(!has_changes(corrupt, rows_from_tags(corrupt), {}, {}), "已變更判定：損毀標籤剛載入時不算已變更");
}

// --- 第 3 項：背景工作只套用到發起時的文件 ---------------------------------------

void test_document_session()
{
    // 模擬 TagController：pending 只在 accepts 時寫入
    DocumentSession session;
    std::optional<std::string> pending;
    auto complete = [&](const DocumentSession::Ticket& ticket, std::string value) {
        if (session.accepts(ticket))
            pending = std::move(value);
    };

    session.open();  // 開啟 A
    const auto import_a = session.begin("cover:cover art (front)");
    session.open();  // 匯入進行中改開 B（apply_loaded 會清空 pending）
    pending.reset();
    complete(import_a, "A 的封面");
    check(!pending, "第3項：較晚完成的匯入（發起於 A）不會寫進 B 的待儲存狀態");

    const auto import_b1 = session.begin("cover:cover art (front)");
    const auto import_b2 = session.begin("cover:cover art (front)");
    complete(import_b2, "第二次");
    complete(import_b1, "第一次（較晚完成）");
    check(pending == "第二次", "第3項：同一欄位以最後發起的匯入為準，較早發起、較晚完成的結果被丟棄");

    const auto cue = session.begin("cuesheet");
    const auto save = session.begin("save");
    check(session.accepts(cue) && session.accepts(save), "第3項：不同欄位的工作互不影響");
    session.open();  // 重新載入（例如儲存後）
    check(!session.accepts(cue) && !session.accepts(save), "第3項：重新載入後，先前發起的工作一律不再套用");
}

// --- 第 8 項：封面預覽上限 -----------------------------------------------------

std::uint32_t crc32(const unsigned char* data, std::size_t size)
{
    std::uint32_t crc = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (int k = 0; k < 8; ++k)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

void store_be32(unsigned char* p, std::uint32_t v)
{
    p[0] = static_cast<unsigned char>(v >> 24);
    p[1] = static_cast<unsigned char>(v >> 16);
    p[2] = static_cast<unsigned char>(v >> 8);
    p[3] = static_cast<unsigned char>(v);
}

// 以 WIC 產生指定尺寸的 PNG（灰階漸層）
std::vector<unsigned char> make_png(UINT width, UINT height)
{
    std::vector<unsigned char> result;
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) ||
        FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)) ||
        FAILED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) ||
        FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) ||
        FAILED(encoder->CreateNewFrame(&frame, nullptr)) || FAILED(frame->Initialize(nullptr)) ||
        FAILED(frame->SetSize(width, height)))
        return result;
    WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
    if (FAILED(frame->SetPixelFormat(&format)))
        return result;
    const UINT stride = (width * 3 + 3) & ~3u;
    std::vector<BYTE> pixels(static_cast<std::size_t>(stride) * height);
    for (UINT y = 0; y < height; ++y)
        for (UINT x = 0; x < width * 3; ++x)
            pixels[static_cast<std::size_t>(y) * stride + x] = static_cast<BYTE>((x + y) & 0xFF);
    if (FAILED(frame->WritePixels(height, stride, static_cast<UINT>(pixels.size()), pixels.data())) ||
        FAILED(frame->Commit()) || FAILED(encoder->Commit()))
        return result;
    HGLOBAL global = nullptr;
    GetHGlobalFromStream(stream.Get(), &global);
    STATSTG stat{};
    stream->Stat(&stat, STATFLAG_NONAME);
    const auto* bytes = static_cast<const unsigned char*>(GlobalLock(global));
    result.assign(bytes, bytes + stat.cbSize.QuadPart);
    GlobalUnlock(global);
    return result;
}

// 惡意 PNG：把 IHDR 宣告的寬高改大（並重算 CRC），實際像素資料仍是小圖
std::vector<unsigned char> patch_png_size(std::vector<unsigned char> png, std::uint32_t width, std::uint32_t height)
{
    // 8 位元組簽章 + IHDR（長度 4、類型 4、資料 13、CRC 4）
    if (png.size() < 33)
        return {};
    store_be32(&png[16], width);
    store_be32(&png[20], height);
    store_be32(&png[29], crc32(&png[12], 17));
    return png;
}

std::size_t peak_private_bytes()
{
    PROCESS_MEMORY_COUNTERS counters{};
    counters.cb = sizeof(counters);
    GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters));
    return counters.PeakPagefileUsage;
}

void write_bytes(const fs::path& path, const std::vector<unsigned char>& bytes)
{
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()),
                                                static_cast<std::streamsize>(bytes.size()));
}

void test_cover_preview(const fs::path& work)
{
    check(!plan_preview(60000, 60000, 512), "第8項：60000×60000 超過上限，不解碼");
    check(!plan_preview(16384, 16384, 512), "第8項：16384×16384（2.7 億像素）超過像素總數上限");
    check(!plan_preview(16385, 10, 512), "第8項：寬度超過 16384 時不解碼");
    check(!plan_preview(0, 10, 512), "第8項：寬度為 0 時不解碼");
    const auto big = plan_preview(8000, 8000, 512);
    check(big && big->scaled && big->width == 512 && big->height == 512, "第8項：8000×8000（6400 萬像素）縮成 512×512");
    const auto little = plan_preview(100, 50, 512);
    check(little && !little->scaled && little->width == 100 && little->height == 50, "第8項：小圖不縮放");
    const auto clamped = plan_preview(4000, 2000, 100000);
    check(clamped && clamped->width == kMaxPreviewSize, "第8項：max_size 限制在 1024 以內");

    const auto png = make_png(1200, 800);
    check(!png.empty(), "第8項：以 WIC 產生 1200×800 PNG");
    auto image = decode_image(png);
    check(image && image->width == 512 && image->height == 341 && image->pixels.size() == 512u * 341u * 4u,
          "第8項：1200×800 縮成 512×341，緩衝區大小正確");
    const auto tiny = make_png(64, 64);
    image = decode_image(tiny);
    check(image && image->width == 64 && image->height == 64, "第8項：64×64 原尺寸顯示");

    // 縮圖失敗：0.1.0 會改用原始尺寸（1200×800）配置緩衝區；現在放棄預覽
    testing::force_scaler_failure(true);
    image = decode_image(png);
    check(!image, "第8項：縮圖失敗時回傳 nullopt（顯示預設圖），不改用原始尺寸");
    image = decode_image(tiny);
    check(image && image->width == 64, "第8項：不需要縮圖的小圖不受縮圖失敗影響");
    testing::force_scaler_failure(false);

    // 惡意測試檔：IHDR 宣告 60000×60000（0.1.0 在縮圖失敗時會嘗試配置 14.4 GB）
    const fs::path dir = work / "malicious";
    fs::create_directories(dir);
    const auto huge = patch_png_size(tiny, 60000, 60000);
    const auto wide = patch_png_size(tiny, 16000, 16000);
    write_bytes(dir / "cover-60000x60000.png", huge);
    write_bytes(dir / "cover-16000x16000.png", wide);
    const std::size_t before = peak_private_bytes();
    testing::force_scaler_failure(true);
    check(!decode_image(huge), "第8項 惡意 PNG：宣告 60000×60000、縮圖失敗 → 不解碼");
    check(!decode_image(wide), "第8項 惡意 PNG：宣告 16000×16000（2.56 億像素）、縮圖失敗 → 不解碼");
    testing::force_scaler_failure(false);
    check(!decode_image(huge), "第8項 惡意 PNG：宣告 60000×60000、縮圖正常 → 仍拒絕");
    const std::size_t grown = peak_private_bytes() - before;
    check(grown < 64u * 1024 * 1024, std::format("第8項 惡意 PNG：峰值記憶體增加 {} KB（< 64 MB）", grown / 1024));
}

} // namespace

int wmain(int argc, wchar_t* argv[])
{
    if (argc != 3) {
        std::println(stderr, "usage: gui_logic_tests <work dir> <sample.ape>");
        return 2;
    }
    const fs::path work = argv[1];
    fs::create_directories(work);
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    std::setvbuf(stdout, nullptr, _IONBF, 0);  // 當掉時也看得到已完成的項目
    try {
        test_tag_edit(work, argv[2]);
        test_display_order(work, argv[2]);
        test_document_session();
        test_cover_preview(work);
    } catch (const std::exception& e) {
        check(false, std::format("未預期的例外：{}", e.what()));
    }

    CoUninitialize();
    std::println("{}", g_failures == 0 ? "gui_logic_tests 全部通過" : std::format("gui_logic_tests {} 項失敗", g_failures));
    return g_failures == 0 ? 0 : 1;
}
