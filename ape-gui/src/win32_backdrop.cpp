#include "win32_backdrop.h"

#include <dwmapi.h>

namespace ape_gui {

HRESULT apply_backdrop(HWND hwnd, Backdrop backdrop)
{
    if (hwnd == nullptr)
        return E_HANDLE;

    DWM_SYSTEMBACKDROP_TYPE type = DWMSBT_NONE;
    switch (backdrop) {
    case Backdrop::none: type = DWMSBT_NONE; break;
    case Backdrop::mica: type = DWMSBT_MAINWINDOW; break;
    case Backdrop::acrylic: type = DWMSBT_TRANSIENTWINDOW; break;
    }

    // 把框架延伸到整個工作區（client area），系統材質才會出現在視窗內容後方
    const MARGINS margins = backdrop == Backdrop::none ? MARGINS{0, 0, 0, 0} : MARGINS{-1, -1, -1, -1};
    DwmExtendFrameIntoClientArea(hwnd, &margins);

    return DwmSetWindowAttribute(hwnd, DWMWA_SYSTEMBACKDROP_TYPE, &type, sizeof(type));
}

HRESULT use_dark_title_bar(HWND hwnd, bool dark)
{
    const BOOL value = dark ? TRUE : FALSE;
    return DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &value, sizeof(value));
}

} // namespace ape_gui
