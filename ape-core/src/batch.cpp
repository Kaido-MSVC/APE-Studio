#include "ape/batch.h"

#include <algorithm>
#include <atomic>
#include <thread>
#include <vector>

namespace ape {

std::size_t run_batch(std::size_t count, int jobs, std::stop_token stop,
                      const std::function<void(std::size_t index)>& work)
{
    std::atomic<std::size_t> next{0};
    std::atomic<std::size_t> started{0};

    auto worker = [&] {
        for (;;) {
            if (stop.stop_requested())
                return;
            const std::size_t index = next.fetch_add(1);
            if (index >= count)
                return;
            started.fetch_add(1);
            work(index);
        }
    };

    const auto threads = static_cast<std::size_t>(std::max(1, jobs));
    if (threads == 1 || count <= 1) {
        worker();
    } else {
        std::vector<std::jthread> pool;
        pool.reserve(std::min(threads, count));
        for (std::size_t i = 0; i < std::min(threads, count); ++i)
            pool.emplace_back(worker);
    } // jthread 在此 join
    return started.load();
}

} // namespace ape
