#include "cover_image.h"

#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>

namespace ape_gui {

using Microsoft::WRL::ComPtr;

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
            SUCCEEDED(decoder->GetFrame(0, &frame)) && SUCCEEDED(frame->GetSize(&width, &height)) && width > 0 &&
            height > 0;

        if (ok) {
            IWICBitmapSource* source = frame.Get();
            UINT out_w = width;
            UINT out_h = height;
            if (std::max(width, height) > max_size) {
                const double scale = static_cast<double>(max_size) / std::max(width, height);
                out_w = std::max(1u, static_cast<UINT>(width * scale));
                out_h = std::max(1u, static_cast<UINT>(height * scale));
                if (SUCCEEDED(factory->CreateBitmapScaler(&scaler)) &&
                    SUCCEEDED(scaler->Initialize(frame.Get(), out_w, out_h, WICBitmapInterpolationModeFant)))
                    source = scaler.Get();
                else
                    out_w = width, out_h = height;
            }
            if (SUCCEEDED(factory->CreateFormatConverter(&converter)) &&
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
