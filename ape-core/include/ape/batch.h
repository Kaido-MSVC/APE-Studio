#pragma once

// 批次工作：固定數量的工作執行緒依序領取工作，GUI 與 CLI 共用。

#include <cstddef>
#include <functional>
#include <stop_token>

namespace ape {

// 以 jobs 個執行緒處理 0..count-1 的工作，全部完成（或取消後已開始的工作結束）才回傳。
// 取消後不再領取新工作；work 自行依 stop 決定是否中斷進行中的工作。
// 回傳實際開始處理的工作數。
std::size_t run_batch(std::size_t count, int jobs, std::stop_token stop,
                      const std::function<void(std::size_t index)>& work);

} // namespace ape
