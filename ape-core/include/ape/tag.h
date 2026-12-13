#pragma once

// APEv2 標籤、封面、Cuesheet（規格 5.5）。GUI 與 CLI 共用。

#include "ape/core.h"

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ape {

// 標準封面欄位（SDK 定義）與業界慣例的其他封面欄位
inline constexpr std::string_view kCoverFront = "Cover Art (front)";
inline constexpr std::string_view kCoverBack = "Cover Art (back)";  // 業界慣例，SDK 未定義
inline constexpr std::string_view kCuesheetField = "Cuesheet";      // foobar2000／EAC 慣例

enum class FieldType { text, binary, external, reserved };
std::string_view field_type_name(FieldType type);

struct TagField {
    std::string name;
    FieldType type = FieldType::text;
    bool read_only = false;
    std::string source = "ape";              // "ape" 或 "id3v1"（只有 ID3v1、沒有 APE 標籤時）
    std::vector<std::string> values;          // 文字欄位（UTF-8），多值以 SDK 的 NUL 分隔拆開
    std::vector<unsigned char> data;          // 二進位欄位
};

struct TagInfo {
    bool has_ape_tag = false;
    int ape_tag_version = 0;     // 2000 = APEv2.0、1000 = APEv1
    bool has_id3v1 = false;
    std::int64_t tag_bytes = 0;  // APE 標籤（含標頭）＋ ID3v1
    bool corrupt = false;        // 標籤結構損毀，可能只讀到部分欄位
    std::vector<TagField> fields;
};

std::expected<TagInfo, Error> read_tags(const std::filesystem::path& file);

struct TagEdit {
    struct Text {
        std::string name;
        std::vector<std::string> values;  // 空陣列等於刪除
    };
    struct Binary {
        std::string name;
        std::vector<unsigned char> data;
    };
    bool clear = false;                  // 先清除全部欄位
    std::vector<std::string> remove;     // 要刪除的欄位
    std::vector<Text> set_text;          // 新增或取代
    std::vector<Binary> set_binary;      // 新增或取代（封面等）
    bool keep_id3v1 = false;
};

struct TagWriteResult {
    bool id3v1_present = false;  // 原檔有 ID3v1
    bool id3v1_removed = false;  // 這次寫入移除了 ID3v1
    int field_count = 0;         // 寫入後的 APE 欄位數
};

std::expected<TagWriteResult, Error> write_tags(const std::filesystem::path& file, const TagEdit& edit);

// APE 檔尾標籤宣告的範圍是否超出檔案或與音訊資料重疊（回傳 tag_overlaps_audio）。
// 這種檔案交給 SDK 寫入標籤、轉檔或解碼時，會截到音訊、無限迴圈或輸出錯誤的尾端資料。
std::optional<Error> check_tag_region(const std::filesystem::path& ape_file);

// 這個檔案的格式是否允許寫入標籤：APL 依規格唯讀（errc::apl_read_only）；
// 3.98 以前的 APE 沒有描述區塊、無法可靠取得音訊結尾（errc::tag_legacy_format）。
std::optional<Error> check_tag_write_supported(const std::filesystem::path& file);

// 欄位名稱檢查：ASCII 0x20–0x7E、2～255 字元、不可為 APEv2 保留名稱
std::optional<Error> validate_field_name(std::string_view name);

// 封面欄位值：「副檔名 + NUL + 圖片資料」
std::expected<std::vector<unsigned char>, Error> make_cover_value(const std::filesystem::path& image);
struct CoverImage {
    std::string extension;  // 含點，例如 ".jpg"
    std::vector<unsigned char> data;
};
std::expected<CoverImage, Error> parse_cover_value(const std::vector<unsigned char>& value);

// CUE 文字的編碼
struct CueEncoding {
    enum class Kind { automatic, utf8, ansi, codepage } kind = Kind::automatic;
    unsigned codepage = 0;
};
std::optional<CueEncoding> parse_cue_encoding(std::string_view text);
struct CueText {
    std::string utf8;      // 轉成 UTF-8、去掉 BOM 的內容
    std::string encoding;  // 實際使用的編碼："utf8"、"utf16le"、"utf16be"、"ansi(950)"、"cp932"…
};
std::expected<CueText, Error> read_cue_file(const std::filesystem::path& cue, CueEncoding encoding);

// WAV／AIFF 內的中繼資料轉成 APEv2 欄位（規格 5.5.5）：有 ID3v2（`id3 `／`ID3 ` 區塊）時以 ID3v2 為準，
// 沒有或損毀時才用 WAV 的 LIST INFO。只讀取來源檔，不修改。
struct ImportedTags {
    std::string source;  // "id3v2"、"riff_info"；空字串表示沒有可轉換的資料
    std::vector<TagEdit::Text> text;
    std::vector<TagEdit::Binary> binary;
    std::vector<std::string> notes;  // 略過的項目與原因（已翻譯）
    std::size_t field_count() const { return text.size() + binary.size(); }
};
ImportedTags read_import_tags(const std::filesystem::path& audio);

// 把資料寫成檔案（暫存檔＋改名，沿用覆寫政策）。output 指到 sources 中的任何一個檔案時一律拒絕
// （errc::output_is_source），用於封面與 CUE 匯出，避免覆寫來源的 APE／APL。
OpResult write_file(const std::filesystem::path& output, const std::vector<unsigned char>& bytes,
                    OverwritePolicy policy, const SourceSet* sources = nullptr, const OutputPlan* outputs = nullptr);

} // namespace ape
