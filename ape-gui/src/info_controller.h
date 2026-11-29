#pragma once

#include "context.h"

#include <filesystem>

namespace ape_gui {

// 音訊資訊（規格 5.6）：ape::read_info 與 ape::read_tags 的摘要，讀取在背景執行
class InfoController {
public:
    explicit InfoController(Context& context);
    void load(const std::filesystem::path& file);
    void refresh_texts();  // 語言變更後重新產生標籤文字

private:
    Context& ctx_;
    std::filesystem::path file_;
    int generation_ = 0;
};

} // namespace ape_gui
