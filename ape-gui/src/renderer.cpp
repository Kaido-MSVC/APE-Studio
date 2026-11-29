#include "renderer.h"

#include <windows.h>
#include <d3d12.h>

#include <format>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace ape_gui {
namespace {

fs::path marker_path(const AppPaths& paths) { return paths.local / L"render-start.flag"; }
fs::path record_path(const AppPaths& paths) { return paths.local / L"renderer-fallback.txt"; }

std::string read_first_line(const fs::path& file)
{
    std::ifstream in(file, std::ios::binary);
    std::string line;
    std::getline(in, line);
    if (!line.empty() && line.back() == '\r')
        line.pop_back();
    return line;
}

void write_text(const fs::path& file, const std::string& text)
{
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out << text;
}

bool test_failure(std::wstring_view kind)
{
    wchar_t value[32] = {};
    return GetEnvironmentVariableW(L"APE_STUDIO_TEST_RENDER_FAIL", value, static_cast<DWORD>(std::size(value))) > 0 &&
           kind == value;
}

// D3D12 預檢：只確認預設介面卡支援 feature level 11.0，不建立裝置（ppDevice 為 nullptr）。
// 以動態載入呼叫，d3d12.dll 不存在時同樣視為失敗。
std::optional<std::string> d3d12_preflight()
{
    if (test_failure(L"preflight"))
        return "APE_STUDIO_TEST_RENDER_FAIL=preflight";
    HMODULE module = LoadLibraryExW(L"d3d12.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (module == nullptr)
        return "d3d12.dll not found";
    const auto create = reinterpret_cast<PFN_D3D12_CREATE_DEVICE>(GetProcAddress(module, "D3D12CreateDevice"));
    std::optional<std::string> error;
    if (create == nullptr) {
        error = "D3D12CreateDevice not found";
    } else {
        const HRESULT hr = create(nullptr, D3D_FEATURE_LEVEL_11_0, __uuidof(ID3D12Device), nullptr);
        if (FAILED(hr))
            error = std::format("D3D12CreateDevice HRESULT {:#010x}", static_cast<unsigned long>(hr));
    }
    FreeLibrary(module);
    return error;
}

} // namespace

RendererChoice choose_renderer(const AppPaths& paths, int preference, std::optional<int> override_preference,
                               std::string_view version)
{
    std::error_code ec;
    // 第 2 層：上次以 Skia 啟動後沒有刪除標記，表示啟動中途失敗
    if (fs::exists(marker_path(paths), ec)) {
        write_text(record_path(paths), std::format("{}\nprevious_start_failed\n", version));
        fs::remove(marker_path(paths), ec);
    }

    const int effective = override_preference.value_or(preference);
    if (effective == 2)
        return {false, RendererReason::forced, {}};

    // 失敗紀錄只在同一版本有效；程式版本變更後重新嘗試 Skia
    if (fs::exists(record_path(paths), ec) && read_first_line(record_path(paths)) != version)
        fs::remove(record_path(paths), ec);
    if (effective == 0 && has_fallback_record(paths, version))
        return {false, RendererReason::previous_start_failed, {}};

    // 第 1 層：D3D12 預檢（手動指定 Skia 時也要通過）
    if (auto error = d3d12_preflight())
        return {false, RendererReason::preflight_failed, *error};
    return {true, RendererReason::none, {}};
}

void write_start_marker(const AppPaths& paths, std::string_view version)
{
    write_text(marker_path(paths), std::format("skia {}\n", version));
}

void mark_started(const AppPaths& paths)
{
    std::error_code ec;
    fs::remove(marker_path(paths), ec);
}

void clear_fallback_record(const AppPaths& paths)
{
    std::error_code ec;
    fs::remove(record_path(paths), ec);
}

bool has_fallback_record(const AppPaths& paths, std::string_view version)
{
    std::error_code ec;
    return fs::exists(record_path(paths), ec) && read_first_line(record_path(paths)) == version;
}

} // namespace ape_gui
