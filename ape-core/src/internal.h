#pragma once

// ape-core 內部共用的函式（不對 GUI／CLI 公開）

#include "ape/tag.h"

#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace ape::detail {

// 依內容判斷圖片格式，回傳含點的副檔名（".jpg"、".png"…）；不支援時回傳空字串
std::string detect_image_extension(std::span<const unsigned char> data);

// 依 CUE 匯入規則（規格 5.5.4）解讀沒有標明編碼的文字：UTF-16 BOM、UTF-8 BOM 或有效 UTF-8，否則 ANSI。
struct DecodedText {
    std::optional<std::string> utf8;  // 無法以該編碼解讀時為 nullopt
    std::string encoding;             // "utf8"、"utf16le"、"utf16be"、"ansi(cp950)"、"cp932"…
};
DecodedText decode_text(std::string_view raw, CueEncoding encoding);

// 寫入 APE 標籤，不檢查副檔名（encode 寫入暫存檔時使用）
std::expected<TagWriteResult, Error> write_tags_unchecked(const std::filesystem::path& file, const TagEdit& edit);

} // namespace ape::detail
