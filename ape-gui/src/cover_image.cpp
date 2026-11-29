#include "cover_image.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>

namespace ape_gui {

using Microsoft::WRL::ComPtr;

namespace {
std::atomic<bool> g_force_scaler_failure{false};
}

void testing::force_scaler_failure(bool enabled)
{
    g_force_scaler_failure.store(enabled);
}

std::optional<PreviewSize> plan_preview(std::uint32_t width, std::uint32_t height, std::uint32_t max_size)
{
    if (width == 0 || height == 0 || width > kMaxSourceSide || height > kMaxSourceSide ||
        static_cast<std::uint64_t>(width) * height > kMaxSourcePixels)
        return std::nullopt;
    max_size = std::clamp<std::uint32_t>(max_size, 1, kMaxPreviewSize);
    const std::uint32_t longest = std::max(width, height);
    if (longest <= max_size)
        return PreviewSize{width, height, false};
    const double scale = static_cast<double>(max_size) / longest;
    PreviewSize size;
    size.width = std::clamp<std::uint32_t>(static_cast<std::uint32_t>(width * scale), 1, max_size);
    size.height = std::clamp<std::uint32_t>(static_cast<std::uint32_t>(height * scale), 1, max_size);
    size.scaled = true;
    return size;
}

std::optional<RgbaImage> decode_image(const std::vector<unsigned char>& data, std::uint32_t max_size)
{
    if (data.empty() || data.size() > 0x7FFFFFFF)
        return std::nullopt;

    // 背景執行緒自行初始化 COM（MTA）
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    std::optional<RgbaImage> result;
    {
        ComPtr<IWICImagingFactory> factory;
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapDecoder> decoder;
        ComPtr<IWICBitmapFrameDecode> frame;
        ComPtr<IWICFormatConverter> converter;
        ComPtr<IWICBitmapScaler> scaler;
        UINT width = 0;
        UINT height = 0;

        const bool ok =
            SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) &&
            SUCCEEDED(factory->CreateStream(&stream)) &&
            SUCCEEDED(stream->InitializeFromMemory(const_cast<BYTE*>(data.data()), static_cast<DWORD>(data.size()))) &&
            SUCCEEDED(factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) &&
            SUCCEEDED(decoder->GetFrame(0, &frame)) && SUCCEEDED(frame->GetSize(&width, &height));

        // 尺寸先檢查再解碼：超過上限的圖片不建立任何像素緩衝區
        const auto size = ok ? plan_preview(width, height, max_size) : std::nullopt;
        if (size) {
            IWICBitmapSource* source = frame.Get();
            bool usable = true;
            if (size->scaled) {
                // 縮圖失敗時放棄預覽，不改用原始尺寸
                usable = !g_force_scaler_failure.load() && SUCCEEDED(factory->CreateBitmapScaler(&scaler)) &&
                         SUCCEEDED(scaler->Initialize(frame.Get(), size->width, size->height, WICBitmapInterpolationModeFant));
                source = scaler.Get();
            }
            UINT out_w = 0;
            UINT out_h = 0;
            // 實際輸出尺寸必須與規劃相同（縮圖器或解碼器回報的尺寸不符時不配置）
            if (usable && SUCCEEDED(source->GetSize(&out_w, &out_h)) && out_w == size->width && out_h == size->height &&
                SUCCEEDED(factory->CreateFormatConverter(&converter)) &&
                SUCCEEDED(converter->Initialize(source, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr,
                                                0.0, WICBitmapPaletteTypeCustom))) {
                RgbaImage image;
                image.width = out_w;
                image.height = out_h;
                image.pixels.resize(static_cast<std::size_t>(out_w) * out_h * 4);
                if (SUCCEEDED(converter->CopyPixels(nullptr, out_w * 4, static_cast<UINT>(image.pixels.size()),
                                                    image.pixels.data())))
                    result = std::move(image);
            }
        }
    }
    if (SUCCEEDED(com))
        CoUninitialize();
    return result;
}

} // namespace ape_gui
