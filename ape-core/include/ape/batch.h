#pragma once

// 批次工作：固定數量的工作執行緒依序領取工作，GUI 與 CLI 共用。

#include <cstddef>
#include <filesystem>
#include <functional>
#include <span>
#include <stop_token>
#include <string>
#include <vector>

namespace ape {

enum class InputKind { audio, ape_or_apl, writable_ape };

struct BatchInput {
    std::filesystem::path file;
    std::filesystem::path root;
    bool inaccessible = false;
};

// 明確指定的檔案由核心驗證內容，只有資料夾展開時依操作篩選副檔名。
std::vector<BatchInput> scan_inputs(std::span<const std::filesystem::path> paths, InputKind kind,
                                    bool recursive, std::stop_token stop = {});
std::wstring input_filter_pattern(InputKind kind);
std::wstring input_path_key(const std::filesystem::path& path);

// 以 jobs 個執行緒處理 0..count-1 的工作，全部完成（或取消後已開始的工作結束）才回傳。
// 取消後不再領取新工作；work 自行依 stop 決定是否中斷進行中的工作。
// 回傳實際開始處理的工作數。
std::size_t run_batch(std::size_t count, int jobs, std::stop_token stop,
                      const std::function<void(std::size_t index)>& work);

} // namespace ape
