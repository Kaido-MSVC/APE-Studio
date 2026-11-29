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

// 封面預覽的上限。封面欄位最大 64 MB，圖片檔頭宣告的尺寸由檔案作者控制，不可信任。
inline constexpr std::uint32_t kMaxPreviewSize = 1024;        // 預覽的長邊上限（max_size 會被限制在此以內）
inline constexpr std::uint32_t kMaxSourceSide = 16384;        // 來源圖片的寬或高上限
inline constexpr std::uint64_t kMaxSourcePixels = 64'000'000;  // 來源圖片的像素總數上限

// 預覽的輸出尺寸：長邊縮小到 max_size 以內。來源尺寸為 0 或超過上限時回傳 nullopt（不解碼）。
struct PreviewSize {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    bool scaled = false;  // 需要縮圖
};
std::optional<PreviewSize> plan_preview(std::uint32_t width, std::uint32_t height, std::uint32_t max_size);

// 以 Windows Imaging Component 解碼封面圖片（在背景執行緒呼叫）。長邊縮小到 max_size 以內；
// 尺寸超過上限或縮圖失敗時回傳 nullopt（呼叫端顯示預設圖），不會改用原始尺寸配置緩衝區。
std::optional<RgbaImage> decode_image(const std::vector<unsigned char>& data, std::uint32_t max_size = 512);

namespace testing {
// 測試用：讓之後的縮圖步驟一律失敗（模擬 WIC 的 CreateBitmapScaler／Initialize 失敗）
void force_scaler_failure(bool enabled);
} // namespace testing

} // namespace ape_gui
