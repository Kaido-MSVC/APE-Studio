#pragma once

#include "context.h"

#include "ape/core.h"

#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <thread>
#include <vector>

namespace ape_gui {

// 批次佇列（規格 6.3）。工作在背景執行緒以 ape::run_batch 執行，GUI 只顯示狀態。
class QueueController {
public:
    explicit QueueController(Context& context);
    ~QueueController();

    // 加入檔案或資料夾（對話方塊、拖放、自我測試共用）；資料夾掃描在背景進行
    void add_paths(std::vector<std::filesystem::path> paths);
    void start();
    void cancel();
    void cancel_and_close();
    void refresh_texts();  // 語言或設定變更後重算 C++ 產生的文字

    struct Entry {
        std::filesystem::path path;
        std::filesystem::path root;  // 從資料夾加入時為該資料夾，用於在自訂輸出資料夾下保留結構
        ItemState state = ItemState::Pending;
        float progress = 0;
        std::string detail;
        bool selected = false;
        std::filesystem::path output;
        std::string error_id;
        std::wstring key;  // 去除重複用：正規化後的小寫完整路徑
        bool inaccessible = false;  // 列舉階段的錯誤，仍以獨立工作顯示
    };
    const std::vector<Entry>& entries() const { return entries_; }
    bool running() const { return run_ != nullptr; }
    bool busy() const { return running() || ctx_.ui->global<Queue>().get_scanning(); }

    std::function<void()> on_batch_finished;  // 自我測試使用
    std::function<void()> on_entries_added;   // 自我測試使用

private:
    struct Run;

    void wire();
    void sync_options_from_ui();
    void rebuild_model();
    void update_counts();
    void poll();
    void finish(std::shared_ptr<Run> run);
    void merge_scanned(std::vector<Entry> found);

    Context& ctx_;
    std::vector<Entry> entries_;
    std::shared_ptr<slint::VectorModel<QueueItem>> model_;
    std::shared_ptr<Run> run_;
    std::jthread worker_;
    slint::Timer poll_timer_;
    std::filesystem::path last_output_folder_;
    bool close_after_batch_ = false;
};

} // namespace ape_gui
