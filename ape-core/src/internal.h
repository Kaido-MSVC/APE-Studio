#pragma once

// ape-core 內部共用的函式（不對 GUI／CLI 公開）

#include "ape/tag.h"

#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace ape::detail {

std::filesystem::path make_staging_directory(const std::filesystem::path& destination, std::error_code& error);

// 依內容判斷圖片格式，回傳含點的副檔名（".jpg"、".png"…）；不支援時回傳空字串
std::string detect_image_extension(std::span<const unsigned char> data);

// 依 CUE 匯入規則（規格 5.5.4）解讀沒有標明編碼的文字：UTF-16 BOM、UTF-8 BOM 或有效 UTF-8，否則 ANSI。
struct DecodedText {
    std::optional<std::string> utf8;  // 無法以該編碼解讀時為 nullopt
    std::string encoding;             // "utf8"、"utf16le"、"utf16be"、"ansi(cp950)"、"cp932"…
};
DecodedText decode_text(std::string_view raw, CueEncoding encoding);

// 不經過 SDK、以 SDK 13.50 相同規則讀出的 APE 檔頭欄位（找不到 "MAC " 描述區塊或讀取失敗時為 nullopt）
struct ApeHeaderFacts {
    std::int64_t junk_bytes = 0;            // 描述區塊之前的資料（ID3v2 等）
    int version = 0;                        // 格式版本 × 1000
    std::uint32_t total_frames = 0;
    std::int64_t seek_elements = 0;         // SDK 會配置的 seek table 項目數（可能為負）
    std::optional<std::int64_t> audio_end;  // 3.98 以後才有：音訊資料（含原始檔尾端資料）的結尾位置
};
constexpr std::optional<std::int64_t> checked_audio_end(std::int64_t fixed_bytes, std::uint64_t frame_bytes) noexcept
{
    if (fixed_bytes < 0 ||
        frame_bytes > static_cast<std::uint64_t>((std::numeric_limits<std::int64_t>::max)() - fixed_bytes))
        return std::nullopt;
    return fixed_bytes + static_cast<std::int64_t>(frame_bytes);
}
std::optional<ApeHeaderFacts> read_ape_header(const std::filesystem::path& file);

// 寫入 APE 標籤，不檢查副檔名（encode 寫入暫存檔時使用）
std::expected<TagWriteResult, Error> write_tags_unchecked(const std::filesystem::path& file, const TagEdit& edit);

// 僅供內部交易流程及回歸測試使用。檔案替換函式回傳 Win32 錯誤碼，0 表示成功。
struct TagTransactionOps {
    decltype(&write_tags_unchecked) edit_staged = write_tags_unchecked;
    unsigned long (*replace)(const std::filesystem::path&, const std::filesystem::path&,
                             const std::filesystem::path&);
};
std::expected<TagWriteResult, Error> write_tags_transaction(const std::filesystem::path& file, const TagEdit& edit,
                                                          const TagTransactionOps& ops);

} // namespace ape::detail
