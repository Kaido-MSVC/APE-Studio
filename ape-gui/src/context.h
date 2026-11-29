#pragma once

#include "main.h"  // 由 ui/main.slint 產生
#include "background.h"
#include "settings.h"

#include <windows.h>

namespace ape_gui {

// 各功能區共用的狀態。生命週期涵蓋整個事件迴圈。
struct Context {
    slint::ComponentHandle<MainWindow> ui;
    AppPaths paths;
    AppSettings settings;
    Background background;

    HWND hwnd() const { return ui->window().win32_hwnd(); }
    void save() const { save_settings(paths, settings); }
};

inline slint::SharedString to_ss(std::string_view text) { return slint::SharedString(text); }

} // namespace ape_gui
