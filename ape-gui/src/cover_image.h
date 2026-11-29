#pragma once

#include <cstdint>
#include <optional>
#include <vector>

namespace ape_gui {

// 解碼後的 RGBA 影像（未預乘 alpha），可在 GUI 執行緒轉成 slint::Image
struct RgbaImage {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> pixels;  // width × height × 4
};

// 以 Windows Imaging Component 解碼封面圖片（在背景執行緒呼叫）。長邊縮小到 max_size 以內。
std::optional<RgbaImage> decode_image(const std::vector<unsigned char>& data, std::uint32_t max_size = 512);

} // namespace ape_gui
