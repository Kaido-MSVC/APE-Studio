#pragma once

#include <filesystem>
#include <functional>
#include <vector>

#include <windows.h>

namespace ape_gui {

// Slint 1.19.1 的 winit 後端不處理檔案總管拖入的檔案（只有 Qt 後端實作），
// 因此直接在 Slint 視窗的 HWND 上註冊 OLE IDropTarget，讀取 CF_HDROP。
struct FileDropHandlers {
    std::function<void(bool has_files)> drag_state;                     // 進入（true）／離開或放下（false）
    std::function<void(std::vector<std::filesystem::path>)> dropped;
};

// 必須在已 OleInitialize 的 GUI 執行緒呼叫。
// 若視窗已被其他元件（例如 winit）註冊，會先撤銷再註冊自己的目標。
// 回傳 RegisterDragDrop 的 HRESULT。
HRESULT register_file_drop(HWND hwnd, FileDropHandlers handlers);

void revoke_file_drop(HWND hwnd);

} // namespace ape_gui
