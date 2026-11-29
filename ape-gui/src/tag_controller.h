#pragma once

#include "context.h"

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

private:
    struct Row {
        std::string name;
        std::string original_name;  // 讀入時的名稱；新欄位為空
        std::string value;
        bool binary = false;
        bool read_only = false;
        std::size_t data_size = 0;
    };

    void wire();
    void apply_loaded(std::filesystem::path file, ape::TagInfo info, bool blocked);
    void push_rows();
    void update_cover();
    void update_cuesheet_text();
    void set_dirty(bool dirty);
    void set_message(std::string text, bool error);
    std::string cover_field() const;
    ape::TagEdit build_edit() const;

    Context& ctx_;
    std::filesystem::path file_;
    ape::TagInfo original_;
    std::vector<Row> rows_;
    // 尚未儲存的封面與 Cuesheet 變更：值為 nullopt 表示刪除
    std::map<std::string, std::optional<std::vector<unsigned char>>> pending_covers_;
    std::optional<std::optional<std::string>> pending_cuesheet_;
    std::shared_ptr<slint::VectorModel<TagRow>> model_;
    int load_generation_ = 0;
    std::string after_load_message_;  // 儲存後重新載入時顯示
};

} // namespace ape_gui
