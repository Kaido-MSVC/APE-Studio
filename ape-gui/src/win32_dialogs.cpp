#include "win32_dialogs.h"

#include "ape/core.h"
#include "ape/i18n.h"

#include <shellapi.h>
#include <shobjidl.h>
#include <wrl/client.h>

namespace ape_gui {
namespace {

using Microsoft::WRL::ComPtr;

void set_initial_folder(IFileDialog* dialog, const std::filesystem::path& folder)
{
    std::error_code ec;
    if (folder.empty() || !std::filesystem::is_directory(folder, ec))
        return;
    ComPtr<IShellItem> item;
    if (SUCCEEDED(SHCreateItemFromParsingName(folder.c_str(), nullptr, IID_PPV_ARGS(&item))))
        dialog->SetFolder(item.Get());
}

void set_filters(IFileDialog* dialog, const std::vector<FileFilter>& filters)
{
    if (filters.empty())
        return;
    std::vector<COMDLG_FILTERSPEC> specs;
    specs.reserve(filters.size());
    for (const auto& filter : filters)
        specs.push_back({filter.label.c_str(), filter.pattern.c_str()});
    dialog->SetFileTypes(static_cast<UINT>(specs.size()), specs.data());
}

std::optional<std::filesystem::path> item_path(IShellItem* item)
{
    PWSTR path = nullptr;
    if (FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)))
        return std::nullopt;
    std::filesystem::path result(path);
    CoTaskMemFree(path);
    return result;
}

std::vector<std::filesystem::path> run_open_dialog(HWND owner, FILEOPENDIALOGOPTIONS extra_options,
                                                   const std::filesystem::path& initial_folder,
                                                   const std::vector<FileFilter>& filters)
{
    std::vector<std::filesystem::path> result;

    ComPtr<IFileOpenDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))))
        return result;

    FILEOPENDIALOGOPTIONS options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_FORCEFILESYSTEM | extra_options);
    if ((extra_options & FOS_PICKFOLDERS) == 0)
        set_filters(dialog.Get(), filters);
    set_initial_folder(dialog.Get(), initial_folder);

    if (FAILED(dialog->Show(owner)))  // 取消時回傳 HRESULT_FROM_WIN32(ERROR_CANCELLED)
        return result;

    ComPtr<IShellItemArray> items;
    if (FAILED(dialog->GetResults(&items)))
        return result;

    DWORD count = 0;
    items->GetCount(&count);
    for (DWORD i = 0; i < count; ++i) {
        ComPtr<IShellItem> item;
        if (SUCCEEDED(items->GetItemAt(i, &item))) {
            if (auto path = item_path(item.Get()))
                result.push_back(std::move(*path));
        }
    }
    return result;
}

DWORD read_personalize_value(const wchar_t* name, DWORD fallback)
{
    DWORD value = fallback;
    DWORD size = sizeof(value);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", name,
                     RRF_RT_REG_DWORD, nullptr, &value, &size) != ERROR_SUCCESS)
        return fallback;
    return value;
}

} // namespace

std::vector<FileFilter> input_filters(ape::InputKind kind)
{
    return {{ape::from_utf8(ape::tr(kind == ape::InputKind::audio ? "Audio files" : "Monkey's Audio files")),
             ape::input_filter_pattern(kind)},
            {ape::from_utf8(ape::tr("All files")), L"*.*"}};
}

std::vector<std::filesystem::path> pick_files(HWND owner, const std::filesystem::path& initial_folder,
                                              const std::vector<FileFilter>& filters)
{
    return run_open_dialog(owner, FOS_ALLOWMULTISELECT | FOS_FILEMUSTEXIST, initial_folder, filters);
}

std::optional<std::filesystem::path> pick_file(HWND owner, const std::filesystem::path& initial_folder,
                                               const std::vector<FileFilter>& filters)
{
    auto files = run_open_dialog(owner, FOS_FILEMUSTEXIST, initial_folder, filters);
    if (files.empty())
        return std::nullopt;
    return files.front();
}

std::optional<std::filesystem::path> pick_folder(HWND owner, const std::filesystem::path& initial_folder)
{
    auto folders = run_open_dialog(owner, FOS_PICKFOLDERS, initial_folder, {});
    if (folders.empty())
        return std::nullopt;
    return folders.front();
}

std::optional<std::filesystem::path> save_file(HWND owner, const std::filesystem::path& initial_folder,
                                               const std::wstring& default_name, const std::vector<FileFilter>& filters)
{
    ComPtr<IFileSaveDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))))
        return std::nullopt;

    FILEOPENDIALOGOPTIONS options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_OVERWRITEPROMPT);
    set_filters(dialog.Get(), filters);
    set_initial_folder(dialog.Get(), initial_folder);
    dialog->SetFileName(default_name.c_str());
    // 預設副檔名取自預設檔名，例如 "a.cue" → "cue"
    const auto dot = default_name.rfind(L'.');
    if (dot != std::wstring::npos)
        dialog->SetDefaultExtension(default_name.c_str() + dot + 1);

    if (FAILED(dialog->Show(owner)))
        return std::nullopt;
    ComPtr<IShellItem> item;
    if (FAILED(dialog->GetResult(&item)))
        return std::nullopt;
    return item_path(item.Get());
}

void open_folder(const std::filesystem::path& folder)
{
    ShellExecuteW(nullptr, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

bool system_uses_dark_apps()
{
    return read_personalize_value(L"AppsUseLightTheme", 1) == 0;
}

bool system_transparency_enabled()
{
    return read_personalize_value(L"EnableTransparency", 1) != 0;
}

} // namespace ape_gui
