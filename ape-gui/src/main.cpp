// APE Studio GUI（Slint）。所有編解碼與標籤工作都透過 ape-core，GUI 不直接呼叫 SDK。
//
// 自我測試（整合測試與手動驗收用）：
//   ape-studio.exe --self-test <報告.json> [--self-test-batch encode|decode|convert|verify
//                  --level <等級> --output-dir <資料夾> [--overwrite <政策>] [--verify-mode quick|full] <輸入...>]
//                  [--self-test-action retry-skia] [--theme ...] [--transparency ...] [--lang ...] [--page ...]
//   視窗正常建立後執行指定動作，把結果寫入報告（UTF-8 JSON）並結束。
//   設定 APE_GUI_KEEP_OPEN 時不自動結束（供截圖）。測試請以 APE_STUDIO_DATA_DIR 指定獨立的資料夾。
// 一般參數：--renderer=skia|femtovg（疑難排解用）、--lang <語言>、--theme、--transparency、--page、
//           --open <APE／APL 檔>（在標籤頁開啟，驗收用）
// 測試用環境變數：APE_STUDIO_TEST_COVER_SCALER_FAIL=1 讓封面預覽的縮圖步驟一律失敗（確認顯示預設圖）

#include <windows.h>
#include <ole2.h>

#include "context.h"
#include "cover_image.h"
#include "info_controller.h"
#include "queue_controller.h"
#include "renderer.h"
#include "tag_controller.h"
#include "win32_backdrop.h"
#include "win32_dialogs.h"
#include "win32_drop_target.h"

#include "ape/core.h"
#include "ape/i18n.h"
#include "ape/json.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace ape_gui;

namespace {

constexpr std::string_view kVersion = APE_STUDIO_VERSION;

struct CommandLine {
    std::optional<int> renderer;  // 1 Skia、2 femtovg
    std::optional<std::string> language;
    std::optional<int> theme;
    std::optional<int> transparency;
    std::optional<Page> page;
    std::optional<fs::path> self_test_report;
    std::optional<fs::path> open_file;
    std::optional<std::string> batch_mode;
    std::string batch_level = "normal";
    std::string batch_overwrite = "fail";
    std::string batch_verify = "full";
    fs::path batch_output;
    std::vector<fs::path> batch_inputs;
    std::vector<std::string> actions;
};

std::optional<Page> parse_page(std::string_view name)
{
    if (name == "queue") return Page::Queue;
    if (name == "tags") return Page::Tags;
    if (name == "info") return Page::Info;
    if (name == "settings") return Page::Settings;
    if (name == "about") return Page::About;
    return std::nullopt;
}

CommandLine parse_command_line()
{
    CommandLine cl;
    const std::span<wchar_t*> args(__wargv, static_cast<std::size_t>(__argc));
    for (std::size_t i = 1; i < args.size(); ++i) {
        const std::string arg = ape::to_utf8(args[i]);
        auto next = [&]() -> std::string { return i + 1 < args.size() ? ape::to_utf8(args[++i]) : std::string(); };
        auto next_path = [&]() -> fs::path { return i + 1 < args.size() ? fs::path(args[++i]) : fs::path(); };
        if (arg == "--renderer=skia")
            cl.renderer = 1;
        else if (arg == "--renderer=femtovg")
            cl.renderer = 2;
        else if (arg == "--lang")
            cl.language = next();
        else if (arg == "--theme") {
            const auto v = next();
            cl.theme = v == "light" ? 1 : v == "dark" ? 2 : 0;
        } else if (arg == "--transparency") {
            const auto v = next();
            cl.transparency = v == "mica" ? 1 : v == "off" ? 2 : 0;
        } else if (arg == "--page")
            cl.page = parse_page(next());
        else if (arg == "--open")
            cl.open_file = next_path();
        else if (arg == "--self-test")
            cl.self_test_report = next_path();
        else if (arg == "--self-test-batch")
            cl.batch_mode = next();
        else if (arg == "--self-test-action")
            cl.actions.push_back(next());
        else if (arg == "--level")
            cl.batch_level = next();
        else if (arg == "--overwrite")
            cl.batch_overwrite = next();
        else if (arg == "--verify-mode")
            cl.batch_verify = next();
        else if (arg == "--output-dir")
            cl.batch_output = next_path();
        else if (!arg.starts_with("--"))
            cl.batch_inputs.emplace_back(args[i]);
    }
    return cl;
}

std::string_view language_code(int index)
{
    switch (index) {
    case 1: return "zh_TW";
    case 2: return "en";
    case 3: return "ja";
    default: return "system";
    }
}

int language_index(std::string_view code)
{
    if (code == "zh_TW") return 1;
    if (code == "en") return 2;
    if (code == "ja") return 3;
    return 0;
}

// 介面語言：Slint 的 bundled translations 與 ape-core 的翻譯表一起切換（執行中立即生效）
void apply_language(const AppSettings& settings)
{
    const std::string code = settings.language == "system" ? ape::system_language() : settings.language;
    ape::set_language(code);
    slint::select_bundled_translation(code == "en" ? std::string_view() : std::string_view(code));
}

// 透明效果與色彩主題（規格 6.1.1）
class Appearance {
public:
    Appearance(Context& ctx, RendererChoice renderer) : ctx_(ctx), renderer_(renderer) {}

    void update(bool window_ready)
    {
        const auto& s = ctx_.settings;
        const bool dark = s.theme == 1 ? false : s.theme == 2 ? true : system_uses_dark_apps();
        const bool system_transparency = system_transparency_enabled();

        Material material = Material::Opaque;
        int reason = 0;
        if (s.transparency == 2) {
            material = Material::Opaque;
        } else if (!system_transparency) {
            reason = 1;  // Windows 關閉了透明效果：一律不透明，恢復後自動還原
        } else if (s.transparency == 1) {
            if (!window_ready) {
                material = Material::Opaque;  // HWND 尚未建立，稍後再套用
            } else if (mica_ || SUCCEEDED(apply_backdrop(ctx_.hwnd(), Backdrop::mica))) {
                mica_ = true;
                material = Material::Mica;
            } else {
                reason = 2;
            }
        } else {
            material = renderer_.skia ? Material::Glass : Material::GlassNoBlur;
            reason = renderer_.skia ? 0 : 3;
        }
        if (mica_ && material != Material::Mica && window_ready) {
            apply_backdrop(ctx_.hwnd(), Backdrop::none);
            mica_ = false;
        }

        const auto& theme = ctx_.ui->global<Theme>();
        theme.set_dark(dark);
        theme.set_material(material);
        ctx_.ui->global<Settings>().set_transparency_reason(reason);
        if (window_ready)
            use_dark_title_bar(ctx_.hwnd(), dark);
        material_ = material;
        reason_ = reason;
        dark_ = dark;
    }

    Material material() const { return material_; }
    int reason() const { return reason_; }
    bool dark() const { return dark_; }

private:
    Context& ctx_;
    RendererChoice renderer_;
    bool mica_ = false;
    Material material_ = Material::Opaque;
    int reason_ = 0;
    bool dark_ = false;
};

std::string_view material_name(Material m)
{
    switch (m) {
    case Material::Glass: return "glass";
    case Material::GlassNoBlur: return "glass-no-blur";
    case Material::Mica: return "mica";
    case Material::Opaque: return "opaque";
    }
    return "unknown";
}

std::string_view state_name(ItemState s)
{
    switch (s) {
    case ItemState::Pending: return "pending";
    case ItemState::Running: return "running";
    case ItemState::Done: return "ok";
    case ItemState::Skipped: return "skipped";
    case ItemState::Failed: return "failed";
    case ItemState::Invalid: return "invalid";
    case ItemState::Cancelled: return "cancelled";
    }
    return "unknown";
}

std::string_view reason_name(RendererReason r)
{
    switch (r) {
    case RendererReason::none: return "none";
    case RendererReason::previous_start_failed: return "previous_start_failed";
    case RendererReason::preflight_failed: return "preflight_failed";
    case RendererReason::forced: return "forced";
    }
    return "unknown";
}

bool keep_open()
{
    return GetEnvironmentVariableW(L"APE_GUI_KEEP_OPEN", nullptr, 0) != 0;
}

bool test_failure(std::wstring_view kind)
{
    wchar_t value[32] = {};
    return GetEnvironmentVariableW(L"APE_STUDIO_TEST_RENDER_FAIL", value, static_cast<DWORD>(std::size(value))) > 0 &&
           kind == value;
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    const CommandLine cl = parse_command_line();

    // RegisterDragDrop 必須用 OleInitialize（CoInitializeEx 會讓它失敗）；OleInitialize 同時建立 STA，
    // 也滿足 IFileOpenDialog 的需求（規格 6.3、6.4）
    const HRESULT ole = OleInitialize(nullptr);

    AppPaths paths = app_paths();
    AppSettings settings = load_settings(paths);
    if (cl.language) {
        if (const auto code = ape::normalize_language(*cl.language))
            settings.language = *code;
    }
    if (cl.theme)
        settings.theme = *cl.theme;
    if (cl.transparency)
        settings.transparency = *cl.transparency;
    if (cl.self_test_report)
        settings.open_output_when_done = false;

    // 渲染器選擇（規格 6.1.2）：select_backend 在一個程序內只能呼叫一次，條件不符會中止程式
    const RendererChoice renderer = choose_renderer(paths, settings.renderer, cl.renderer, kVersion);
    if (renderer.skia)
        write_start_marker(paths, kVersion);
    slint::select_backend({.backend = "winit", .renderer = renderer.skia ? "skia" : "femtovg"});

    Context ctx{MainWindow::create(), std::move(paths), std::move(settings), {}};
    auto& ui = ctx.ui;
    apply_language(ctx.settings);

    const auto& app = ui->global<App>();
    app.set_version(to_ss(kVersion));
    app.set_sdk_version(to_ss(ape::sdk_version()));
    if (cl.page)
        app.set_page(*cl.page);

    const auto& settings_global = ui->global<Settings>();
    settings_global.set_theme(ctx.settings.theme);
    settings_global.set_transparency(ctx.settings.transparency);
    settings_global.set_renderer(ctx.settings.renderer);
    settings_global.set_language(language_index(ctx.settings.language));
    settings_global.set_jobs(ctx.settings.jobs);
    settings_global.set_threads(ctx.settings.threads);
    settings_global.set_open_output_when_done(ctx.settings.open_output_when_done);
    settings_global.set_import_tags(ctx.settings.import_tags);
    settings_global.set_renderer_active(to_ss(renderer.skia ? "Skia (D3D12)" : "femtovg (OpenGL)"));
    settings_global.set_renderer_reason(static_cast<int>(renderer.reason));
    settings_global.set_logical_processors(ape::logical_processor_count());
    settings_global.set_data_folder(to_ss(ape::path_to_utf8(ctx.paths.roaming)));

    wchar_t scaler_fail[8] = {};
    if (GetEnvironmentVariableW(L"APE_STUDIO_TEST_COVER_SCALER_FAIL", scaler_fail, static_cast<DWORD>(std::size(scaler_fail))) > 0 &&
        std::wstring_view(scaler_fail) == L"1")
        testing::force_scaler_failure(true);

    QueueController queue(ctx);
    TagController tags(ctx);
    if (cl.open_file) {
        app.set_page(Page::Tags);
        tags.load(*cl.open_file);
    }
    InfoController info(ctx);
    Appearance appearance(ctx, renderer);
    appearance.update(false);

    settings_global.on_changed([&] {
        const auto& g = ui->global<Settings>();
        auto& s = ctx.settings;
        const std::string old_language = s.language;
        s.theme = g.get_theme();
        s.transparency = g.get_transparency();
        s.renderer = g.get_renderer();
        s.language = std::string(language_code(g.get_language()));
        s.jobs = std::clamp(g.get_jobs(), 0, 64);
        s.threads = std::clamp(g.get_threads(), 1, 32);
        s.open_output_when_done = g.get_open_output_when_done();
        s.import_tags = g.get_import_tags();
        ctx.save();
        appearance.update(true);
        if (s.language != old_language) {
            apply_language(s);
            tags.refresh_texts();
            info.refresh_texts();
        }
        queue.refresh_texts();
    });
    settings_global.on_retry_skia([&] {
        clear_fallback_record(ctx.paths);
        ui->global<Settings>().set_retry_requested(true);
    });

    ui->window().on_close_requested([&] {
        if (!tags.can_leave())
            return slint::CloseRequestResponse::KeepWindowShown;
        if (queue.running()) {
            queue.cancel_and_close();
            return slint::CloseRequestResponse::KeepWindowShown;
        }
        return slint::CloseRequestResponse::HideWindow;
    });

    // 視窗顯示後才有 HWND：套用 DWM 材質、註冊拖放
    HWND hwnd = nullptr;
    slint::Timer setup;
    setup.start(slint::TimerMode::SingleShot, std::chrono::milliseconds(150), [&] {
        hwnd = ctx.hwnd();
        appearance.update(true);
        register_file_drop(hwnd, {
            .drag_state = [&](bool has_files) { ui->global<App>().set_external_drag(has_files); },
            .dropped = [&](std::vector<fs::path> files) {
                switch (ui->global<App>().get_page()) {
                case Page::Tags: tags.load(files.front()); break;
                case Page::Info: info.load(files.front()); break;
                default:
                    ui->global<App>().set_page(Page::Queue);
                    queue.add_paths(std::move(files));
                    break;
                }
            },
        });
        // 測試用：模擬 Skia 啟動中途失敗（啟動標記寫入後、刪除前結束程序）
        if (renderer.skia && test_failure(L"startup"))
            ExitProcess(3);
    });

    // 啟動穩定約 2 秒後刪除啟動標記（第 2 層備援）
    slint::Timer started;
    if (renderer.skia)
        started.start(slint::TimerMode::SingleShot, std::chrono::seconds(2), [&] { mark_started(ctx.paths); });

    // Windows 的淺色／深色與透明效果設定：定期確認，系統設定改變時自動跟著變
    slint::Timer system_watch;
    system_watch.start(slint::TimerMode::Repeated, std::chrono::seconds(2), [&] {
        if (hwnd)
            appearance.update(true);
    });

    // 自我測試
    slint::Timer self_test;
    auto write_report = [&] {
        ape::JsonWriter json;
        json.begin_object()
            .field("renderer", renderer.skia ? "skia" : "femtovg")
            .field("renderer_reason", reason_name(renderer.reason))
            .field("renderer_detail", std::string_view(renderer.preflight_detail))
            .field("retry_requested", ui->global<Settings>().get_retry_requested())
            .field("fallback_record", has_fallback_record(ctx.paths, kVersion))
            .field("material", material_name(appearance.material()))
            .field("transparency_reason", appearance.reason())
            .field("dark", appearance.dark())
            .field("language", ape::current_language());
        json.key("queue").begin_array();
        for (const auto& entry : queue.entries()) {
            json.begin_object()
                .field("input", ape::path_to_utf8(entry.path))
                .field("output", ape::path_to_utf8(entry.output))
                .field("status", state_name(entry.state))
                .field("error_id", std::string_view(entry.error_id))
                .end_object();
        }
        json.end_array().end_object();
        std::ofstream(*cl.self_test_report, std::ios::binary | std::ios::trunc) << json.str() << "\n";
    };
    auto finish_self_test = [&] {
        write_report();
        if (!keep_open())
            slint::quit_event_loop();
    };
    if (cl.self_test_report) {
        self_test.start(slint::TimerMode::SingleShot, std::chrono::milliseconds(400), [&] {
            for (const auto& action : cl.actions) {
                if (action == "retry-skia")
                    ui->global<Settings>().invoke_retry_skia();
            }
            if (cl.batch_mode) {
                // 與使用者操作相同的路徑：設定佇列選項 → 加入檔案 → 開始
                const auto& q = ui->global<Queue>();
                const std::string& m = *cl.batch_mode;
                q.set_mode(m == "decode" ? JobMode::Decode : m == "convert" ? JobMode::Convert
                           : m == "verify" ? JobMode::Verify : JobMode::Encode);
                const auto level = ape::parse_compression_level(cl.batch_level).value_or(ape::CompressionLevel::normal);
                q.set_level(std::to_underlying(level) / 1000 - 1);
                q.set_verify_mode(cl.batch_verify == "quick" ? 0 : 1);
                const auto policy = ape::parse_overwrite_policy(cl.batch_overwrite).value_or(ape::OverwritePolicy::fail);
                q.set_overwrite(policy == ape::OverwritePolicy::skip ? 1 : policy == ape::OverwritePolicy::rename ? 2
                                : policy == ape::OverwritePolicy::overwrite ? 3 : 0);
                q.set_custom_output(!cl.batch_output.empty());
                q.set_output_folder(to_ss(ape::path_to_utf8(cl.batch_output)));
                q.invoke_options_changed();
                queue.on_entries_added = [&] { ui->global<Queue>().invoke_start(); };
                queue.on_batch_finished = [&] {
                    self_test.start(slint::TimerMode::SingleShot, std::chrono::milliseconds(200), finish_self_test);
                };
                queue.add_paths(cl.batch_inputs);
            } else {
                // 等啟動標記刪除（2 秒）後再寫報告
                self_test.start(slint::TimerMode::SingleShot, std::chrono::milliseconds(2300), finish_self_test);
            }
        });
    }

    ui->run();

    // 正常結束：事件迴圈運作過，啟動標記一定可以刪除
    if (renderer.skia)
        mark_started(ctx.paths);
    revoke_file_drop(hwnd);
    if (SUCCEEDED(ole))
        OleUninitialize();
    return 0;
}
