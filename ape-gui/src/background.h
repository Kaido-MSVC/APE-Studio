#pragma once

#include <slint.h>

#include <algorithm>
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

namespace ape_gui {

// GUI 執行緒不得因編解碼或檔案工作阻塞（規格 6.4）。所有耗時工作都交給這裡的背景執行緒，
// 結果以 slint::invoke_from_event_loop 送回 GUI 執行緒。解構時等待所有工作結束。
class Background {
public:
    Background() = default;
    Background(const Background&) = delete;
    Background& operator=(const Background&) = delete;
    ~Background()
    {
        std::lock_guard lock(mutex_);
        tasks_.clear();  // jthread 解構時 join
    }

    void run(std::function<void()> work)
    {
        std::lock_guard lock(mutex_);
        std::erase_if(tasks_, [](const Task& t) { return t.done->load(); });
        auto done = std::make_shared<std::atomic<bool>>(false);
        tasks_.push_back({done, std::jthread([work = std::move(work), done] {
                              work();
                              done->store(true);
                          })});
    }

private:
    struct Task {
        std::shared_ptr<std::atomic<bool>> done;
        std::jthread thread;
    };
    std::mutex mutex_;
    std::vector<Task> tasks_;
};

// 在 GUI 執行緒執行
template <typename F>
void post_to_ui(F&& f)
{
    slint::invoke_from_event_loop(std::forward<F>(f));
}

} // namespace ape_gui
