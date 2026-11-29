#pragma once

#include <windows.h>

namespace ape_gui {

enum class Backdrop {
    none,      // DWMSBT_NONE：由應用程式自行繪製背景（備援顯示）
    mica,      // DWMSBT_MAINWINDOW
    acrylic,   // DWMSBT_TRANSIENTWINDOW
};

// 套用 DWM 系統背景材質；回傳 DwmSetWindowAttribute 的 HRESULT
HRESULT apply_backdrop(HWND hwnd, Backdrop backdrop);

// 讓標題列跟隨深色模式
HRESULT use_dark_title_bar(HWND hwnd, bool dark);

} // namespace ape_gui
