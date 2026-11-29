#pragma once

// 標籤編輯器的資料處理（與 Slint 無關，供 TagController 使用並可單元測試）

#include "ape/tag.h"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ape_gui {

// 標籤編輯器的一列
struct TagRowState {
    std::string name;
    std::string original_name;                 // 讀入時的名稱；新欄位為空
    std::string value;                         // 畫面上的文字（多值以「; 」連接）
    std::string original_value;                // 讀入時畫面上的文字
    std::vector<std::string> original_values;  // 讀入時的原始值（保留 NUL 分隔的多值、前後空白與空值）
    bool binary = false;
    bool read_only = false;
    std::size_t data_size = 0;
};

// 多值在畫面上以「; 」連接；使用者編輯後以「;」拆開並去掉前後空白、略過空值
std::string join_display_values(const std::vector<std::string>& values);
std::vector<std::string> split_display_values(std::string_view text);

// 封面與 Cuesheet 由專屬區塊處理，不列在欄位清單
bool is_special_field(std::string_view name);

std::vector<TagRowState> rows_from_tags(const ape::TagInfo& info);

// 尚未儲存的封面與 Cuesheet 變更：值為 nullopt 表示刪除
using PendingCovers = std::map<std::string, std::optional<std::vector<unsigned char>>>;
using PendingCuesheet = std::optional<std::optional<std::string>>;

// 只送出實際變更的欄位：沒有編輯過的欄位不放進 TagEdit，ape-core 保留檔案中的原始值。
// 標籤損毀（只能整個重寫）時，未編輯的欄位以讀入時的原始值寫回，不經過畫面文字的拆分。
ape::TagEdit build_tag_edit(const ape::TagInfo& original, const std::vector<TagRowState>& rows,
                            const PendingCovers& covers, const PendingCuesheet& cuesheet, bool keep_id3v1);

// 欄位的顯示順序（只影響畫面，不影響存檔）：Title、Artist、Album、Album Artist、Year、Track、Genre
// 等標準欄位固定在前（依 kStandardFieldOrder），其他欄位依名稱排序（不分大小寫，同名維持原順序）。
// 回傳 rows 的索引，依顯示順序排列。
std::vector<std::size_t> display_order(const std::vector<TagRowState>& rows);

// 畫面上的內容與檔案是否不同（決定「已變更」與儲存按鈕）。沒有實際效果的操作不算變更，
// 例如把值改了又改回、刪除檔案中不存在的封面、新增名稱或值為空的列。
bool has_changes(const ape::TagInfo& original, const std::vector<TagRowState>& rows, const PendingCovers& covers,
                 const PendingCuesheet& cuesheet);

// 背景工作的對象檢查。每次開啟（或重新載入）檔案時文件世代加一；
// 工作發起時取得 Ticket，完成時若文件已不同（或同一欄位已有較新的工作）就丟棄結果。
class DocumentSession {
public:
    struct Ticket {
        std::uint64_t document = 0;
        std::uint64_t operation = 0;
        std::string slot;
    };

    std::uint64_t open() { return ++document_; }
    std::uint64_t document() const { return document_; }

    Ticket begin(std::string slot)
    {
        const std::uint64_t operation = ++operations_[slot];
        return {document_, operation, std::move(slot)};
    }

    bool accepts(const Ticket& ticket) const
    {
        if (ticket.document != document_)
            return false;
        const auto it = operations_.find(ticket.slot);
        return it != operations_.end() && it->second == ticket.operation;
    }

private:
    std::uint64_t document_ = 0;
    std::map<std::string, std::uint64_t> operations_;
};

} // namespace ape_gui
