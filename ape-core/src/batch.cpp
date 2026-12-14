#include "ape/batch.h"
#include "ape/core.h"

#include <algorithm>
#include <atomic>
#include <thread>

#define NOMINMAX
#include <windows.h>

namespace ape {
namespace fs = std::filesystem;
namespace {

constexpr std::wstring_view audio_extensions[] = {L".wav", L".wave", L".rf64", L".aif", L".aiff",
    L".aifc", L".w64", L".snd", L".au", L".caf"};
constexpr std::wstring_view ape_extensions[] = {L".ape", L".mac", L".apl"};

std::span<const std::wstring_view> extensions(InputKind kind)
{
    if (kind == InputKind::audio)
        return audio_extensions;
    const std::span<const std::wstring_view> all = ape_extensions;
    return kind == InputKind::writable_ape ? all.first(2) : all;
}

bool matches(const fs::path& file, InputKind kind)
{
    if (kind != InputKind::audio) {
        const auto type = sdk_file_kind(file);
        return type == SdkFileKind::ape || (type == SdkFileKind::apl && kind == InputKind::ape_or_apl);
    }
    const auto ext = file.extension().native();
    return std::ranges::any_of(extensions(kind), [&](std::wstring_view supported) {
        return CompareStringOrdinal(ext.data(), static_cast<int>(ext.size()),
                                    supported.data(), static_cast<int>(supported.size()), TRUE) == CSTR_EQUAL;
    });
}

} // namespace

std::wstring input_filter_pattern(InputKind kind)
{
    std::wstring pattern;
    for (const auto extension : extensions(kind)) {
        if (!pattern.empty())
            pattern += L';';
        pattern += L'*';
        pattern += extension;
    }
    return pattern;
}

std::wstring input_path_key(const fs::path& path)
{
    std::error_code ec;
    const fs::path canonical = fs::weakly_canonical(path, ec);
    std::wstring key = (ec ? path : canonical).native();
    CharLowerBuffW(key.data(), static_cast<DWORD>(key.size()));
    return key;
}

std::vector<BatchInput> scan_inputs(std::span<const fs::path> paths, InputKind kind,
                                    bool recursive, std::stop_token stop)
{
    std::vector<BatchInput> result;
    for (const auto& path : paths) {
        if (stop.stop_requested())
            break;
        std::error_code ec;
        const auto status = fs::status(path, ec);
        if (!fs::is_directory(status)) {
            result.push_back({path, {}, !fs::is_regular_file(status)});
            continue;
        }
        // 各資料夾分開列舉，某個子資料夾失敗時仍能走訪同層的其他資料夾。
        const auto first = result.size();
        std::vector<fs::path> folders{path};
        while (!folders.empty() && !stop.stop_requested()) {
            auto folder = std::move(folders.back());
            folders.pop_back();
            for (fs::directory_iterator it(folder, ec), end; !ec && it != end && !stop.stop_requested();
                 it.increment(ec)) {
                std::error_code entry_error;
                const auto entry_status = it->status(entry_error);
                if (entry_error) {
                    result.push_back({it->path(), path, true});
                } else if (fs::is_regular_file(entry_status) && matches(it->path(), kind)) {
                    result.push_back({it->path(), path});
                } else if (recursive && fs::is_directory(entry_status)) {
                    const DWORD attributes = GetFileAttributesW(it->path().c_str());
                    if (attributes == INVALID_FILE_ATTRIBUTES)
                        result.push_back({it->path(), path, true});
                    else if ((attributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0)
                        folders.push_back(it->path());
                }
            }
            if (ec)
                result.push_back({folder, path, true});
        }
        std::ranges::sort(result.begin() + static_cast<std::ptrdiff_t>(first), result.end(), {}, &BatchInput::file);
    }
    return result;
}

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
