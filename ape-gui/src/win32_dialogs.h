#pragma once

#include "ape/batch.h"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <windows.h>

namespace ape_gui {

struct FileFilter {
    std::wstring label;    // 例如 "音訊檔案"
    std::wstring pattern;  // 例如 "*.wav;*.ape"
};

std::vector<FileFilter> input_filters(ape::InputKind kind);

// 原生檔案對話方塊（IFileOpenDialog／IFileSaveDialog，規格 6.4）。必須在已 OleInitialize 的 GUI 執行緒呼叫。
// initial_folder 為空或不存在時由系統決定。使用者取消時回傳空清單或 nullopt。
std::vector<std::filesystem::path> pick_files(HWND owner, const std::filesystem::path& initial_folder,
                                              const std::vector<FileFilter>& filters);
std::optional<std::filesystem::path> pick_file(HWND owner, const std::filesystem::path& initial_folder,
                                               const std::vector<FileFilter>& filters);
std::optional<std::filesystem::path> pick_folder(HWND owner, const std::filesystem::path& initial_folder);
std::optional<std::filesystem::path> save_file(HWND owner, const std::filesystem::path& initial_folder,
                                               const std::wstring& default_name, const std::vector<FileFilter>& filters);

// 以檔案總管開啟資料夾
void open_folder(const std::filesystem::path& folder);

// Windows 個人化設定（HKCU\...\Themes\Personalize）
bool system_uses_dark_apps();
bool system_transparency_enabled();

} // namespace ape_gui
