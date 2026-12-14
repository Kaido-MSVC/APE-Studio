#pragma once

#include "context.h"
#include "tag_edit.h"

#include "ape/tag.h"

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace ape_gui {

// 標籤編輯器（規格 5.5、6.2）。讀寫一律透過 ape-core 的 read_tags／write_tags，
// 與 CLI 使用同一套安全檢查（標籤範圍、唯讀屬性、檔案鎖定、ID3v1 規則）。
class TagController {
public:
    explicit TagController(Context& context);
    void load(const std::filesystem::path& file);
    void refresh_texts();
    bool can_leave();

private:
    void wire();
    void load_document(const std::filesystem::path& file);
    void apply_loaded(std::filesystem::path file, ape::TagInfo info, bool blocked, bool read_only_format,
                      bool read_only_apl);
    void push_rows();
    void update_cover();
    void update_cuesheet_text();
    void set_dirty(bool dirty);
    void update_dirty();  // 依畫面內容與檔案是否不同設定「已變更」
    std::optional<std::size_t> row_index(int display_index) const;
    void set_message(std::string text, bool error);
    std::string cover_field() const;
    ape::TagEdit build_edit() const;

    Context& ctx_;
    std::filesystem::path file_;
    ape::TagInfo original_;
    std::vector<TagRowState> rows_;   // 檔案中的原始順序（存檔依此順序）
    std::vector<std::size_t> order_;  // 顯示順序：畫面第 i 列對應 rows_[order_[i]]
    // 尚未儲存的封面與 Cuesheet 變更：值為 nullopt 表示刪除
    PendingCovers pending_covers_;
    PendingCuesheet pending_cuesheet_;
    std::shared_ptr<slint::VectorModel<TagRow>> model_;
    // 背景工作（載入、封面與 CUE 匯入、儲存、封面解碼）只套用到發起時的文件
    DocumentSession session_;
    bool saving_ = false;
    std::string after_load_message_;  // 儲存後重新載入時顯示
};

} // namespace ape_gui
