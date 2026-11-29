#pragma once

// APE Studio 共用核心：GUI 與 CLI 都只透過這裡使用 Monkey's Audio SDK。
// 所有字串（訊息、UTF-8 路徑）一律為 UTF-8。

#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

namespace ape {

enum class CompressionLevel : int {
    fast = 1000,
    normal = 2000,
    high = 3000,
    extra_high = 4000,
    insane = 5000,
};

std::optional<CompressionLevel> parse_compression_level(std::string_view name);
// SDK 數值（1000～5000）轉成 CLI 名稱（fast、normal…），未知時回傳 "unknown"
std::string_view compression_level_name(int sdk_level);

enum class OverwritePolicy {
    fail,       // 輸出檔已存在時失敗（預設）
    overwrite,  // 覆寫既有檔案
    skip,       // 略過
    rename,     // 自動改名為「檔名 (1).ext」
};
std::optional<OverwritePolicy> parse_overwrite_policy(std::string_view name);

enum class VerifyMode {
    quick,  // 以檔案內的 MD5 檢查（SDK 不支援快速驗證的舊檔會自動改用完整驗證）
    full,   // 完整解碼驗證
};
std::optional<VerifyMode> parse_verify_mode(std::string_view name);

// 本專案自訂的錯誤代碼（SDK 代碼為 APE_ERROR_*，範圍 -1～6000）
namespace errc {
inline constexpr int cancelled = 4000;  // 等於 SDK 的 APE_ERROR_USER_STOPPED_PROCESSING
inline constexpr int output_exists = 9001;
inline constexpr int output_same_as_input = 9002;
inline constexpr int output_directory = 9003;
inline constexpr int commit_output = 9004;
inline constexpr int input_not_found = 9005;
inline constexpr int file_read_only = 9006;
inline constexpr int invalid_apl = 9007;
inline constexpr int corrupt_tag = 9008;
inline constexpr int tag_overlaps_audio = 9009;
inline constexpr int read_only_field = 9010;
inline constexpr int invalid_field_name = 9011;
inline constexpr int not_ape_file = 9012;
inline constexpr int invalid_image = 9013;
inline constexpr int field_not_found = 9014;
inline constexpr int cue_decode = 9015;
inline constexpr int tag_write = 9016;
} // namespace errc

struct Error {
    int code = 0;
    std::string id;       // 穩定的英文識別字，例如 "invalid_checksum"，供腳本與 GUI 翻譯使用
    std::string message;  // 繁體中文說明
};

Error make_error(int code, std::string detail = {});

enum class Status {
    ok,
    skipped,    // 依覆寫政策略過，或 SDK 判定不需處理
    failed,
    invalid,    // 驗證未通過（檔案損毀或檢查碼不符）
    cancelled,
};
std::string_view status_name(Status status);

struct RunOptions {
    int threads = 1;                          // SDK 內部執行緒數
    std::stop_token stop;                     // 取消
    std::function<void(double)> progress;     // 0.0～1.0；在工作執行緒上呼叫
};

// encode 時把 WAV／AIFF 內的中繼資料轉成 APEv2 標籤的結果（規格 5.5.5）
struct TagImportReport {
    std::string source;              // "id3v2"、"riff_info"；空字串表示沒有轉換任何欄位
    int field_count = 0;             // 寫入的 APE 欄位數（含封面）
    std::vector<std::string> notes;  // 略過的項目與原因（已翻譯）
};

enum class TagImport {
    convert,  // 預設：轉換 ID3v2（沒有時用 LIST INFO）
    skip,     // --no-import-tags
};

struct OpResult {
    Status status = Status::ok;
    std::filesystem::path output;        // 實際寫入的檔案（略過時為預定的輸出路徑）
    std::optional<Error> error;          // failed、invalid、cancelled、skipped 時說明原因
    VerifyMode verify_mode_used = VerifyMode::full;  // 只有 verify 使用
    std::optional<TagImportReport> tag_import;       // 只有 encode 成功且啟用轉換時
};

struct FileInfo {
    int file_version = 0;          // APE 格式版本 × 1000，例如 3990 = 3.99
    int program_version = 0;       // 編碼程式版本 × 1000；舊檔沒有時為 0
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
    bool quick_verify_supported = false;
    std::string_view container;         // 原始容器："wav"、"rf64"、"aiff"、"w64"、"snd"、"caf"
};

std::expected<FileInfo, Error> read_info(const std::filesystem::path& ape_file);

// .apl 檔交給 SDK 前的安全檢查（規格 5.5.3）；非 .apl 檔回傳 nullopt
std::optional<Error> validate_apl(const std::filesystem::path& file);
bool is_apl_path(const std::filesystem::path& file);

// 依 SDK 格式旗標回傳原始容器的副檔名（含點），例如 ".wav"、".aiff"
std::string_view container_extension(int format_flags);

// 未壓縮音訊 → APE。原始檔的所有區塊照樣存在 APE 內（解碼時逐位元組還原）；
// tag_import 為 convert 時另把 ID3v2／LIST INFO 轉成 APEv2 標籤附加在檔尾。
OpResult encode_file(const std::filesystem::path& input, const std::filesystem::path& output,
                     CompressionLevel level, OverwritePolicy policy, const RunOptions& options,
                     TagImport tag_import = TagImport::convert);
// APE → 原始容器
OpResult decode_file(const std::filesystem::path& input, const std::filesystem::path& output,
                     OverwritePolicy policy, const RunOptions& options);
// APE → APE（重新壓縮／變更等級，保留 APE 標籤）
OpResult convert_file(const std::filesystem::path& input, const std::filesystem::path& output,
                      CompressionLevel level, OverwritePolicy policy, const RunOptions& options);
// 驗證 APE（不寫入任何檔案）
OpResult verify_file(const std::filesystem::path& input, VerifyMode mode, const RunOptions& options);

// 「平行工作數 × 每個工作的 SDK 執行緒數」不超過邏輯處理器數（規格第 8 節）。
// requested_jobs <= 0 表示自動。回傳實際可用的平行工作數（至少 1）。
int plan_parallel_jobs(int requested_jobs, int threads_per_job, int logical_processors);
int logical_processor_count();

std::string to_utf8(std::wstring_view text);
std::string path_to_utf8(const std::filesystem::path& path);
std::wstring from_utf8(std::string_view text);

std::string_view sdk_version();

} // namespace ape
