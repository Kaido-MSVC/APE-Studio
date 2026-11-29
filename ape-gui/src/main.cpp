// ape-gui 可行性原型：
//  1. backdrop-blur 面板，並確認實際使用 Skia 渲染器
//  2. 取得 HWND，測試 DWM Mica（失敗時保留視窗內漸層作為備援）
//  3. IFileOpenDialog 選檔
//  4. 檔案總管拖入：Slint DropArea（實測收不到）→ 改用 Win32 IDropTarget
//
// 自動驗證：ape-studio.exe --self-test <輸出檔> [--mica]
//   啟動後約 1.5 秒把診斷結果寫入輸出檔（UTF-8）並結束。

#include <windows.h>
#include <ole2.h>

#include "main.h"   // 由 ui/main.slint 產生
#include "win32_backdrop.h"
#include "win32_dialogs.h"
#include "win32_drop_target.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace {

std::string to_utf8(std::wstring_view text)
{
    if (text.empty())
        return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                                         nullptr, 0, nullptr, nullptr);
    std::string result(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), size,
                        nullptr, nullptr);
    return result;
}

std::string describe_files(const std::vector<std::filesystem::path>& files, std::string_view source)
{
    std::string text = std::format("{}：{} 個項目", source, files.size());
    for (const auto& file : files)
        text += "\n• " + to_utf8(file.native());
    return text;
}

struct Diagnostics {
    bool skia_selected = false;
    std::optional<int> graphics_api;
    std::optional<int> notifier_error;
    HWND hwnd = nullptr;
    std::optional<HRESULT> backdrop_result;
    std::optional<HRESULT> drop_register_result;
};

void write_report(const std::filesystem::path& file, const Diagnostics& d)
{
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out << "slint_feature_renderer_skia="
#if defined(SLINT_FEATURE_RENDERER_SKIA)
        << 1
#else
        << 0
#endif
        << "\nselect_backend_winit_skia=" << (d.skia_selected ? "ok" : "not-called")
        << "\nrendering_notifier_graphics_api="
        << (d.graphics_api ? std::to_string(*d.graphics_api) : std::string("not-called"))
        << "\nrendering_notifier_error="
        << (d.notifier_error ? std::to_string(*d.notifier_error) : std::string("none"))
        << "\nhwnd=" << std::format("{:#x}", reinterpret_cast<std::uintptr_t>(d.hwnd))
        << "\nhwnd_is_window=" << (d.hwnd && IsWindow(d.hwnd) ? 1 : 0)
        << "\nbackdrop_hresult="
        << (d.backdrop_result ? std::format("{:#010x}", static_cast<unsigned long>(*d.backdrop_result))
                              : std::string("not-applied"))
        << "\nregister_drag_drop_hresult="
        << (d.drop_register_result
                ? std::format("{:#010x}", static_cast<unsigned long>(*d.drop_register_result))
                : std::string("not-called"))
        << "\n";
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    const std::span<wchar_t*> args(__wargv, static_cast<size_t>(__argc));
    std::optional<std::filesystem::path> self_test_report;
    bool start_with_mica = false;
    for (size_t i = 1; i < args.size(); ++i) {
        const std::wstring_view arg(args[i]);
        if (arg == L"--self-test" && i + 1 < args.size())
            self_test_report = std::filesystem::path(args[++i]);
        else if (arg == L"--mica")
            start_with_mica = true;
    }

    // RegisterDragDrop 必須用 OleInitialize（CoInitializeEx 會讓它回傳 E_OUTOFMEMORY）；
    // OleInitialize 同時建立 IFileOpenDialog 需要的 STA。
    const HRESULT ole = OleInitialize(nullptr);

    // 規格第 3 節：backdrop-blur 只有 Skia 支援。條件不符時 Slint 會中止程式。
    slint::select_backend({.backend = "winit", .renderer = "skia"});
    Diagnostics diag;
    diag.skia_selected = true;

    auto ui = MainWindow::create();
    ui->set_renderer_info("渲染器：winit + Skia（select_backend 成功）");

    const auto notifier_error =
        ui->window().set_rendering_notifier([&diag](slint::RenderingState, slint::GraphicsAPI api) {
            if (!diag.graphics_api)
                diag.graphics_api = static_cast<int>(api);
        });
    if (notifier_error)
        diag.notifier_error = static_cast<int>(*notifier_error);

    auto apply_mica = [&](bool enable) {
        const HWND hwnd = ui->window().win32_hwnd();
        diag.hwnd = hwnd;
        const HRESULT hr = ape_gui::apply_backdrop(hwnd, enable ? ape_gui::Backdrop::mica : ape_gui::Backdrop::none);
        diag.backdrop_result = hr;
        // 備援：失敗時維持視窗內漸層
        ui->set_mica_mode(enable && SUCCEEDED(hr));
        ui->set_dwm_info(slint::SharedString(
            std::format("DWM：{} → HRESULT {:#010x}{}", enable ? "Mica" : "無（App 自繪）",
                        static_cast<unsigned long>(hr),
                        SUCCEEDED(hr) ? "" : "（失敗，改用視窗內漸層）")));
    };

    ui->on_toggle_mica([&] { apply_mica(!ui->get_mica_mode()); });

    ui->on_open_files([&] {
        const auto files = ape_gui::pick_files(ui->window().win32_hwnd());
        ui->set_files_info(slint::SharedString(
            files.empty() ? std::string("IFileOpenDialog：已取消") : describe_files(files, "IFileOpenDialog")));
    });

    ui->global<Api>().on_has_files([](const slint::DataTransfer& data) { return data.has_file_paths(); });
    ui->global<Api>().on_files_dropped([&](const slint::DataTransfer& data) {
        const auto files = data.file_paths().value_or(std::vector<std::filesystem::path>{});
        ui->set_files_info(slint::SharedString(describe_files(files, "Slint DropArea")));
        if (self_test_report) {
            std::ofstream(self_test_report->string() + ".drop.txt", std::ios::binary)
                << describe_files(files, "drop");
        }
    });

    // 視窗顯示後才有 HWND
    slint::Timer::single_shot(std::chrono::milliseconds(200), [&] {
        const HWND hwnd = ui->window().win32_hwnd();
        diag.hwnd = hwnd;
        ui->set_window_info(slint::SharedString(
            std::format("HWND：{:#x}（IsWindow={}）", reinterpret_cast<std::uintptr_t>(hwnd),
                        hwnd && IsWindow(hwnd) ? "是" : "否")));
        if (hwnd)
            ape_gui::use_dark_title_bar(hwnd, true);

        // 規格 6.3：Slint DropArea 收不到檔案總管的檔案，改用 IDropTarget
        diag.drop_register_result = ape_gui::register_file_drop(hwnd, {
            .drag_state = [&](bool has_files) { ui->set_external_drag(has_files); },
            .dropped = [&](std::vector<std::filesystem::path> files) {
                ui->set_files_info(slint::SharedString(describe_files(files, "IDropTarget")));
                if (self_test_report) {
                    std::ofstream(self_test_report->string() + ".drop.txt", std::ios::binary)
                        << describe_files(files, "IDropTarget");
                }
            },
        });

        if (start_with_mica)
            apply_mica(true);
    });

    if (self_test_report) {
        slint::Timer::single_shot(std::chrono::milliseconds(1500), [&] {
            write_report(*self_test_report, diag);
            // 設定 APE_GUI_KEEP_OPEN 時保持開啟，供截圖與手動拖放測試
            if (GetEnvironmentVariableW(L"APE_GUI_KEEP_OPEN", nullptr, 0) == 0)
                slint::quit_event_loop();
        });
    }

    ui->run();

    ape_gui::revoke_file_drop(diag.hwnd);
    if (SUCCEEDED(ole))
        OleUninitialize();
    return 0;
}
