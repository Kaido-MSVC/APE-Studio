#pragma once

// ID3v2.3／2.4 解析器（規格 5.5.5）。自行實作，不使用 SDK 或官方 MFC 程式碼。
// 輸入視為不可信資料：所有長度都先檢查範圍，並限制整個標籤與單一 frame 的大小。

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <vector>

namespace ape::id3v2 {

inline constexpr std::size_t kHeaderBytes = 10;
inline constexpr std::size_t kMaxTagBytes = 64u * 1024 * 1024;    // 整個標籤（不含 10 位元組標頭）
inline constexpr std::size_t kMaxFrameBytes = 16u * 1024 * 1024;  // 單一 frame 的內容

// 文字類 frame（T***、TXXX、COMM）
struct TextFrame {
    std::string id;                   // 例如 "TIT2"
    std::string description;          // TXXX、COMM 的說明（UTF-8）
    std::string language;             // COMM 的語言代碼
    std::vector<std::string> values;  // UTF-8；以 NUL 分隔的多值，已去掉空值
};

struct Picture {
    int type = 0;  // 3 = 封面、4 = 封底
    std::string mime;
    std::string description;
    std::vector<unsigned char> data;
};

struct Tag {
    int major = 0;  // 3 或 4
    std::vector<TextFrame> texts;
    std::vector<Picture> pictures;
    std::vector<std::string> other_ids;  // 未轉換的 frame ID（不重複，依出現順序）
    std::vector<std::string> notes;      // 略過的 frame 與原因（已翻譯）
};

// 解析從 "ID3" 開始的資料。結構損毀（標頭錯誤、標籤或 frame 大小超出範圍）時回傳說明（已翻譯）；
// 單一 frame 的內容有問題時只略過該 frame，記在 notes。
std::expected<Tag, std::string> parse(std::span<const unsigned char> bytes);

// 標頭宣告的標籤總長度（含 10 位元組標頭與 v2.4 footer）；不是有效標頭時回傳 0
std::size_t declared_size(std::span<const unsigned char> header);

} // namespace ape::id3v2
