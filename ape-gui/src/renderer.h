#pragma once

#include "settings.h"

#include <optional>
#include <string>

namespace ape_gui {

// 渲染器選擇與 femtovg 備援（規格 6.1.2）
enum class RendererReason {
    none = 0,
    previous_start_failed = 1,  // 啟動標記留下：上次以 Skia 啟動中途失敗
    preflight_failed = 2,       // D3D12 預檢失敗
    forced = 3,                 // 使用者或命令列指定 femtovg
};

struct RendererChoice {
    bool skia = true;
    RendererReason reason = RendererReason::none;
    std::string preflight_detail;  // 預檢失敗的 HRESULT 等，供診斷
};

// preference：0 自動、1 Skia、2 femtovg；override 來自 --renderer=skia|femtovg
// 測試用環境變數 APE_STUDIO_TEST_RENDER_FAIL=preflight 模擬 D3D12 預檢失敗。
RendererChoice choose_renderer(const AppPaths& paths, int preference, std::optional<int> override_preference,
                               std::string_view version);

// 選用 Skia 時在建立視窗前寫入啟動標記；視窗顯示後約 2 秒呼叫 mark_started 刪除
void write_start_marker(const AppPaths& paths, std::string_view version);
void mark_started(const AppPaths& paths);

// 「重新嘗試 Skia」：清除失敗紀錄，下次啟動重新嘗試
void clear_fallback_record(const AppPaths& paths);
bool has_fallback_record(const AppPaths& paths, std::string_view version);

} // namespace ape_gui
