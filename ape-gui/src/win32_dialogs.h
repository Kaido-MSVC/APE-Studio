#pragma once

#include <filesystem>
#include <vector>

#include <windows.h>

namespace ape_gui {

// 以 IFileOpenDialog 選取多個檔案；使用者取消時回傳空清單
std::vector<std::filesystem::path> pick_files(HWND owner);

// 以 IFileOpenDialog + FOS_PICKFOLDERS 選取資料夾
std::vector<std::filesystem::path> pick_folder(HWND owner);

} // namespace ape_gui
