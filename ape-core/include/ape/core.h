#pragma once

// APE Studio 共用核心（原型）：GUI 與 CLI 都只透過這裡使用 Monkey's Audio SDK。

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace ape {

enum class CompressionLevel : int {
    fast = 1000,
    normal = 2000,
    high = 3000,
    extra_high = 4000,
    insane = 5000,
};

std::optional<CompressionLevel> parse_compression_level(std::string_view name);
std::string_view compression_level_name(int sdk_level);

struct Error {
    int code = 0;          // Monkey's Audio SDK 錯誤代碼（APE_ERROR_*）
    std::string message;   // UTF-8
};

struct FileInfo {
    int file_version = 0;          // 例如 3990 = 3.99
    int compression_level = 0;     // SDK 數值（1000～5000）
    int format_flags = 0;
    int sample_rate = 0;
    int bits_per_sample = 0;
    int channels = 0;
    std::int64_t total_blocks = 0;
    std::int64_t length_ms = 0;
    std::int64_t average_bitrate = 0;   // kbps
    std::int64_t wav_total_bytes = 0;   // 解壓後原始檔大小
    std::int64_t ape_total_bytes = 0;   // APE 檔大小
    bool floating_point = false;
};

std::expected<FileInfo, Error> read_info(const std::filesystem::path& ape_file);

std::expected<void, Error> encode_file(const std::filesystem::path& input,
                                       const std::filesystem::path& output,
                                       CompressionLevel level,
                                       int threads = 1);

std::string_view sdk_version();

} // namespace ape
