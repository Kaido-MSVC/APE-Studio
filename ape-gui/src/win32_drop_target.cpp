#include "win32_drop_target.h"

#include <atomic>
#include <string>

#include <ole2.h>
#include <shellapi.h>

namespace ape_gui {
namespace {

FORMATETC hdrop_format()
{
    return FORMATETC{CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
}

class FileDropTarget final : public IDropTarget {
public:
    explicit FileDropTarget(FileDropHandlers handlers) : handlers_(std::move(handlers)) {}

    // IUnknown
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override
    {
        if (object == nullptr)
            return E_POINTER;
        if (riid == IID_IUnknown || riid == IID_IDropTarget) {
            *object = static_cast<IDropTarget*>(this);
            AddRef();
            return S_OK;
        }
        *object = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override
    {
        const ULONG remaining = --refs_;
        if (remaining == 0)
            delete this;
        return remaining;
    }

    // IDropTarget
    HRESULT STDMETHODCALLTYPE DragEnter(IDataObject* data, DWORD, POINTL, DWORD* effect) override
    {
        FORMATETC format = hdrop_format();
        accepting_ = (*effect & DROPEFFECT_COPY) != 0 && data != nullptr && data->QueryGetData(&format) == S_OK;
        *effect = accepting_ ? DROPEFFECT_COPY : DROPEFFECT_NONE;
        if (handlers_.drag_state)
            handlers_.drag_state(accepting_);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DragOver(DWORD, POINTL, DWORD* effect) override
    {
        *effect = accepting_ ? (*effect & DROPEFFECT_COPY) : DROPEFFECT_NONE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DragLeave() override
    {
        accepting_ = false;
        if (handlers_.drag_state)
            handlers_.drag_state(false);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Drop(IDataObject* data, DWORD, POINTL, DWORD* effect) override
    {
        const bool copy_allowed = (*effect & DROPEFFECT_COPY) != 0;
        *effect = DROPEFFECT_NONE;
        std::vector<std::filesystem::path> files;

        FORMATETC format = hdrop_format();
        STGMEDIUM medium{};
        if (accepting_ && copy_allowed && data != nullptr && SUCCEEDED(data->GetData(&format, &medium))) {
            // DragQueryFileW 接收 CF_HDROP 的全域記憶體控制代碼。
            if (auto drop = reinterpret_cast<HDROP>(medium.hGlobal); medium.tymed == TYMED_HGLOBAL && drop != nullptr) {
                const UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
                for (UINT i = 0; i < count; ++i) {
                    const UINT length = DragQueryFileW(drop, i, nullptr, 0);
                    std::wstring path(static_cast<std::size_t>(length) + 1, L'\0');
                    if (length != 0 && DragQueryFileW(drop, i, path.data(), length + 1) == length) {
                        path.resize(length);
                        files.emplace_back(std::move(path));
                    }
                }
            }
            ReleaseStgMedium(&medium);
            if (!files.empty())
                *effect = DROPEFFECT_COPY;
        }

        accepting_ = false;
        if (handlers_.drag_state)
            handlers_.drag_state(false);
        if (!files.empty() && handlers_.dropped)
            handlers_.dropped(std::move(files));
        return S_OK;
    }

private:
    ~FileDropTarget() = default;

    std::atomic<ULONG> refs_{1};
    bool accepting_ = false;
    FileDropHandlers handlers_;
};

} // namespace

HRESULT register_file_drop(HWND hwnd, FileDropHandlers handlers)
{
    if (hwnd == nullptr)
        return E_HANDLE;

    auto* target = new FileDropTarget(std::move(handlers));
    HRESULT hr = RegisterDragDrop(hwnd, target);
    if (hr == DRAGDROP_E_ALREADYREGISTERED) {
        RevokeDragDrop(hwnd);
        hr = RegisterDragDrop(hwnd, target);
    }
    target->Release();   // 註冊成功時 OLE 持有自己的參考
    return hr;
}

void revoke_file_drop(HWND hwnd)
{
    if (hwnd != nullptr)
        RevokeDragDrop(hwnd);
}

} // namespace ape_gui
