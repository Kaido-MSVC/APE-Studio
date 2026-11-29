#include "win32_dialogs.h"

#include <array>

#include <shobjidl.h>
#include <wrl/client.h>

namespace ape_gui {
namespace {

using Microsoft::WRL::ComPtr;

std::vector<std::filesystem::path> run_open_dialog(HWND owner, FILEOPENDIALOGOPTIONS extra_options)
{
    std::vector<std::filesystem::path> result;

    ComPtr<IFileOpenDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))))
        return result;

    FILEOPENDIALOGOPTIONS options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_FORCEFILESYSTEM | extra_options);

    if ((extra_options & FOS_PICKFOLDERS) == 0) {
        static constexpr std::array filters{
            COMDLG_FILTERSPEC{L"音訊檔案 (*.wav;*.ape;*.apl)", L"*.wav;*.ape;*.apl"},
            COMDLG_FILTERSPEC{L"所有檔案 (*.*)", L"*.*"},
        };
        dialog->SetFileTypes(static_cast<UINT>(filters.size()), filters.data());
    }

    if (FAILED(dialog->Show(owner)))   // 取消時回傳 HRESULT_FROM_WIN32(ERROR_CANCELLED)
        return result;

    ComPtr<IShellItemArray> items;
    if (FAILED(dialog->GetResults(&items)))
        return result;

    DWORD count = 0;
    items->GetCount(&count);
    for (DWORD i = 0; i < count; ++i) {
        ComPtr<IShellItem> item;
        if (FAILED(items->GetItemAt(i, &item)))
            continue;
        PWSTR path = nullptr;
        if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
            result.emplace_back(path);
            CoTaskMemFree(path);
        }
    }
    return result;
}

} // namespace

std::vector<std::filesystem::path> pick_files(HWND owner)
{
    return run_open_dialog(owner, FOS_ALLOWMULTISELECT | FOS_FILEMUSTEXIST);
}

std::vector<std::filesystem::path> pick_folder(HWND owner)
{
    return run_open_dialog(owner, FOS_PICKFOLDERS);
}

} // namespace ape_gui
