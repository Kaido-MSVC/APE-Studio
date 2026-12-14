#include "ape/core.h"
#include "ape/i18n.h"
#include "ape/tag.h"
#include "internal.h"

// Monkey's Audio SDK
#include "All.h"
#include "MACLib.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstring>
#include <cwctype>
#include <format>
#include <fstream>
#include <memory>
#include <map>
#include <thread>
#include <utility>

namespace fs = std::filesystem;

namespace ape {

static_assert(errc::cancelled == APE_ERROR_USER_STOPPED_PROCESSING);

namespace {

struct ErrorEntry {
    int code;
    std::string_view id;
    std::string_view message;
};

// 訊息為英文原文（msgid），建立錯誤時依目前語言翻譯
constexpr std::array kErrors{
    ErrorEntry{APE_ERROR_SUCCESS, "success", N_("Success")},
    ErrorEntry{APE_ERROR_IO_READ, "io_read", N_("Failed to read the file")},
    ErrorEntry{APE_ERROR_IO_WRITE, "io_write", N_("Failed to write the file")},
    ErrorEntry{APE_ERROR_INVALID_INPUT_FILE, "invalid_input_file", N_("Invalid input file")},
    ErrorEntry{APE_ERROR_INVALID_OUTPUT_FILE, "invalid_output_file", N_("Cannot create the output file")},
    ErrorEntry{APE_ERROR_INPUT_FILE_TOO_LARGE, "input_file_too_large", N_("The input file is too large")},
    ErrorEntry{APE_ERROR_INPUT_FILE_UNSUPPORTED_BIT_DEPTH, "unsupported_bit_depth", N_("Unsupported bit depth")},
    ErrorEntry{APE_ERROR_INPUT_FILE_UNSUPPORTED_SAMPLE_RATE, "unsupported_sample_rate", N_("Unsupported sample rate")},
    ErrorEntry{APE_ERROR_INPUT_FILE_UNSUPPORTED_CHANNEL_COUNT, "unsupported_channel_count", N_("Unsupported number of channels")},
    ErrorEntry{APE_ERROR_INPUT_FILE_TOO_SMALL, "input_file_too_small", N_("The input file is too small")},
    ErrorEntry{APE_ERROR_INVALID_CHECKSUM, "invalid_checksum", N_("Checksum mismatch; the file may be damaged")},
    ErrorEntry{APE_ERROR_DECOMPRESSING_FRAME, "decompressing_frame", N_("Failed to decode a frame; the file may be damaged")},
    ErrorEntry{APE_ERROR_INITIALIZING_UNMAC, "initializing_unmac", N_("Cannot initialize the decoder")},
    ErrorEntry{APE_ERROR_INVALID_FUNCTION_PARAMETER, "invalid_function_parameter", N_("Invalid function parameter")},
    ErrorEntry{APE_ERROR_UNSUPPORTED_FILE_TYPE, "unsupported_file_type", N_("Unsupported file type")},
    ErrorEntry{APE_ERROR_UNSUPPORTED_FILE_VERSION, "unsupported_file_version", N_("Unsupported file version")},
    ErrorEntry{APE_ERROR_OPENING_FILE_IN_USE, "file_in_use", N_("The file is in use by another program")},
    ErrorEntry{APE_ERROR_UAC_PERMISSION, "permission_denied", N_("Permission denied")},
    ErrorEntry{APE_ERROR_INSUFFICIENT_MEMORY, "insufficient_memory", N_("Not enough memory")},
    ErrorEntry{APE_ERROR_USER_STOPPED_PROCESSING, "cancelled", N_("Cancelled")},
    ErrorEntry{APE_ERROR_SKIPPED, "already_target_format", N_("Already in the target format version and compression level")},
    ErrorEntry{APE_ERROR_BAD_PARAMETER, "bad_parameter", N_("Invalid parameter")},
    ErrorEntry{APE_ERROR_APE_COMPRESS_TOO_MUCH_DATA, "too_much_data", N_("Too much data")},
    ErrorEntry{errc::output_exists, "output_exists", N_("The output file already exists")},
    ErrorEntry{errc::output_same_as_input, "output_same_as_input", N_("The output file is the same as the input file")},
    ErrorEntry{errc::output_directory, "output_directory", N_("Cannot create or use the output folder")},
    ErrorEntry{errc::commit_output, "commit_output", N_("Cannot finish the output file (rename failed)")},
    ErrorEntry{errc::input_not_found, "input_not_found", N_("Input file not found")},
    ErrorEntry{errc::file_read_only, "file_read_only", N_("The file is read-only")},
    ErrorEntry{errc::invalid_apl, "invalid_apl", N_("The APL link file is invalid or contains a path that is not allowed")},
    ErrorEntry{errc::corrupt_tag, "corrupt_tag", N_("The tag is damaged; clear it first, then write it again")},
    ErrorEntry{errc::tag_overlaps_audio, "tag_overlaps_audio", N_("The tag size is invalid (it extends past the file or overlaps the audio data); not processed to protect the audio")},
    ErrorEntry{errc::read_only_field, "read_only_field", N_("The field is read-only")},
    ErrorEntry{errc::invalid_field_name, "invalid_field_name", N_("Invalid field name")},
    ErrorEntry{errc::not_ape_file, "not_ape_file", N_("Not an APE or APL file")},
    ErrorEntry{errc::invalid_image, "invalid_image", N_("Unsupported image")},
    ErrorEntry{errc::field_not_found, "field_not_found", N_("Field not found")},
    ErrorEntry{errc::cue_decode, "cue_decode", N_("Cannot read the CUE file with the specified encoding")},
    ErrorEntry{errc::tag_write, "tag_write", N_("Failed to write the tag")},
    ErrorEntry{errc::output_is_source, "output_is_source", N_("The output path points to one of the source files; it was not overwritten")},
    ErrorEntry{errc::apl_read_only, "apl_read_only", N_("APL link files are read-only; tags cannot be written")},
    ErrorEntry{errc::tag_legacy_format, "tag_legacy_format", N_("Tags cannot be written to this APE file: it is older than 3.98 and the end of the audio data cannot be determined")},
    ErrorEntry{errc::invalid_seek_table, "invalid_seek_table", N_("The seek table is shorter than the number of frames; the file is damaged")},
    ErrorEntry{errc::output_conflict, "output_conflict", N_("Multiple jobs target the same output path; none of them wrote to it")},
    ErrorEntry{errc::tag_recovery, "tag_recovery_failed", N_("Tag recovery failed; inspect the retained staging data")},
    ErrorEntry{errc::tag_changed, "tag_source_changed", N_("The source changed during tag editing; the replacement was not committed")},
    ErrorEntry{errc::tag_multiple_links, "tag_multiple_links", N_("Tags cannot be edited transactionally on files with multiple hard links")},
    ErrorEntry{errc::tag_backup_retained, "tag_backup_retained", N_("The tag was saved, but the original backup could not be removed")},
    ErrorEntry{errc::temporary_cleanup, "temporary_cleanup_failed", N_("The temporary data could not be removed")},
};

struct Level {
    std::string_view name;
    CompressionLevel level;
};

constexpr std::array kLevels{
    Level{"fast", CompressionLevel::fast},
    Level{"normal", CompressionLevel::normal},
    Level{"high", CompressionLevel::high},
    Level{"extra-high", CompressionLevel::extra_high},
    Level{"insane", CompressionLevel::insane},
};

// SDK 進度與取消的橋接
class ProgressBridge final : public APE::IAPEProgressCallback {
public:
    explicit ProgressBridge(const RunOptions& options) : options_(options) {}

    void Progress(int percentage_x1000) override
    {
        if (options_.progress)
            options_.progress(static_cast<double>(percentage_x1000) / 100000.0);
    }

    int GetKillFlag() override
    {
        return options_.stop.stop_requested() ? APE_KILL_FLAG_STOP : APE_KILL_FLAG_CONTINUE;
    }

    APE::CAPEProgressCallbackInfo* info() { return &info_; }

private:
    const RunOptions& options_;
    APE::CAPEProgressCallbackInfo info_{this, nullptr, nullptr, nullptr};
};

OpResult failure(int code, fs::path output = {}, std::string detail = {})
{
    OpResult result;
    result.status = code == APE_ERROR_USER_STOPPED_PROCESSING ? Status::cancelled : Status::failed;
    result.output = std::move(output);
    result.error = make_error(code, std::move(detail));
    return result;
}

int clamp_threads(int threads)
{
    return std::clamp(threads, 1, 32);  // SDK 的 GetNumberThreads 上限為 32
}

struct StagedOutput {
    fs::path directory;
    fs::path file;

    ~StagedOutput() { if (!directory.empty()) cleanup(); }

    std::error_code cleanup() noexcept
    {
        std::error_code error;
        fs::remove(file, error);
        if (!error)
            fs::remove(directory, error);
        return error;
    }

    OpResult finish(OpResult result, const fs::path& output)
    {
        const auto error = cleanup();
        const auto retained = std::exchange(directory, {});
        if (error) {
            auto detail = path_to_utf8(retained) + " (" + std::to_string(error.value()) + ")";
            if (result.error)
                detail += "\n" + result.error->message;
            return failure(errc::temporary_cleanup, output, std::move(detail));
        }
        return result;
    }
};

// 輸出路徑已存在且是來源檔（同一個輸入，或同一批次的其他來源）時回傳錯誤
std::optional<OpResult> check_not_source(const fs::path& input, const fs::path& output, const SourceSet* sources)
{
    const auto out_id = file_id(output);
    if (!out_id) {
        std::error_code error;
        if (fs::exists(output, error) || error)
            return failure(errc::commit_output, output, path_to_utf8(output));
        return std::nullopt;
    }
    if (!input.empty() && file_id(input) == out_id)
        return failure(errc::output_same_as_input, output);
    if (sources && sources->contains(*out_id))
        return failure(errc::output_is_source, output, path_to_utf8(output));
    return std::nullopt;
}

// 開始處理前的檢查；回傳值有內容表示不需（或不能）處理
std::optional<OpResult> precheck(const fs::path& input, const fs::path& output, OverwritePolicy policy,
                                 const RunOptions& options)
{
    if (options.stop.stop_requested())
        return failure(APE_ERROR_USER_STOPPED_PROCESSING, output);

    std::error_code ec;
    if (!fs::is_regular_file(input, ec))
        return failure(errc::input_not_found, output, path_to_utf8(input));

    if (fs::exists(output, ec)) {
        if (fs::is_directory(output, ec))
            return failure(errc::output_directory, output, path_to_utf8(output));
        // 不論覆寫政策：輸出指到任何一個來源檔都拒絕（含硬連結、短檔名等別名）
        if (auto source = check_not_source(input, output, options.sources.get()))
            return source;
        if (policy == OverwritePolicy::fail)
            return failure(errc::output_exists, output, path_to_utf8(output));
        if (policy == OverwritePolicy::skip) {
            OpResult skipped;
            skipped.status = Status::skipped;
            skipped.output = output;
            skipped.error = make_error(errc::output_exists, path_to_utf8(output));
            return skipped;
        }
    }

    const fs::path parent = output.parent_path();
    if (!parent.empty() && !fs::exists(parent, ec)) {
        fs::create_directories(parent, ec);
        if (ec)
            return failure(errc::output_directory, output, path_to_utf8(parent));
    }
    return std::nullopt;
}

fs::path numbered_name(const fs::path& path, int n)
{
    fs::path result = path.parent_path() / std::format(L"{} ({})", path.stem().native(), n);
    result += path.extension();
    return result;
}

// 把暫存檔改名為正式輸出檔
OpResult commit(const fs::path& temp, const fs::path& final_path, OverwritePolicy policy, const fs::path& input,
                const SourceSet* sources, const OutputPlan* outputs)
{
    OpResult result;
    result.output = final_path;

    if (policy == OverwritePolicy::overwrite) {
        // 取代前再確認一次（處理期間目的地可能已變成指向來源的連結）
        if (auto source = check_not_source(input, final_path, sources))
            return *std::move(source);
        if (MoveFileExW(temp.c_str(), final_path.c_str(), MOVEFILE_REPLACE_EXISTING))
            return result;
        return failure(errc::commit_output, final_path, trf("Win32 error {}", GetLastError()));
    }

    // 其餘政策不取代既有檔案；MoveFileExW 不帶 REPLACE_EXISTING 時，目的檔存在會直接失敗，
    // 可避免兩個平行工作寫到同一檔名時互相覆蓋。
    for (int n = 0; n < 10000; ++n) {
        const fs::path candidate = n == 0 ? final_path : numbered_name(final_path, n);
        if (n != 0 && outputs && outputs->reserved(candidate))
            continue;
        if (MoveFileExW(temp.c_str(), candidate.c_str(), 0)) {
            result.output = candidate;
            return result;
        }
        const DWORD error = GetLastError();
        if (error != ERROR_ALREADY_EXISTS && error != ERROR_FILE_EXISTS)
            return failure(errc::commit_output, final_path, trf("Win32 error {}", error));
        if (policy != OverwritePolicy::rename)
            break;
    }

    if (policy == OverwritePolicy::skip) {
        result.status = Status::skipped;
        result.error = make_error(errc::output_exists, path_to_utf8(final_path));
        return result;
    }
    return failure(errc::output_exists, final_path, path_to_utf8(final_path));
}

// 共用流程：檢查 → 寫入暫存檔 →（後處理）→ 改名
template <typename Fn, typename Post>
OpResult write_with_temp(const fs::path& input, const fs::path& output, OverwritePolicy policy,
                         const RunOptions& options, Fn&& run_sdk, Post&& post)
{
    if (auto early = precheck(input, output, policy, options))
        return *std::move(early);

    std::error_code staging_error;
    const auto directory = detail::make_staging_directory(output, staging_error);
    if (staging_error)
        return failure(errc::output_directory, output, path_to_utf8(output.parent_path()));
    StagedOutput temp{directory, directory / L"output.ape"};
    ProgressBridge bridge(options);
    int code = run_sdk(temp.file, bridge.info());
    if (code == APE_ERROR_SUCCESS) {
        if (options.stop.stop_requested()) {
            code = APE_ERROR_USER_STOPPED_PROCESSING;
        } else if (auto error = post(temp.file)) {
            return temp.finish(OpResult{Status::failed, output, *std::move(error), {}}, output);
        }
    }
    if (code == APE_ERROR_SUCCESS && options.stop.stop_requested())
        code = APE_ERROR_USER_STOPPED_PROCESSING;
    if (code != APE_ERROR_SUCCESS) {
        if (code == APE_ERROR_SKIPPED) {
            OpResult skipped;
            skipped.status = Status::skipped;
            skipped.output = output;
            skipped.error = make_error(code);
            return temp.finish(std::move(skipped), output);
        }
        return temp.finish(failure(code, output), output);
    }
    return temp.finish(commit(temp.file, output, policy, input, options.sources.get(), options.outputs), output);
}

template <typename Fn>
OpResult write_with_temp(const fs::path& input, const fs::path& output, OverwritePolicy policy,
                         const RunOptions& options, Fn&& run_sdk)
{
    return write_with_temp(input, output, policy, options, std::forward<Fn>(run_sdk),
                           [](const fs::path&) { return std::optional<Error>(); });
}

} // namespace

Error make_error(int code, std::string detail)
{
    Error error{code, "unknown", std::string(tr("Unknown error"))};
    for (const auto& entry : kErrors) {
        if (entry.code == code) {
            error.id = entry.id;
            error.message = tr(entry.message);
            break;
        }
    }
    if (!detail.empty())
        error.message = trf("{0}: {1}", error.message, detail);
    return error;
}

std::optional<CompressionLevel> parse_compression_level(std::string_view name)
{
    for (const auto& entry : kLevels) {
        if (entry.name == name)
            return entry.level;
    }
    return std::nullopt;
}

std::string_view compression_level_name(int sdk_level)
{
    for (const auto& entry : kLevels) {
        if (std::to_underlying(entry.level) == sdk_level)
            return entry.name;
    }
    return "unknown";
}

std::optional<OverwritePolicy> parse_overwrite_policy(std::string_view name)
{
    if (name == "fail") return OverwritePolicy::fail;
    if (name == "overwrite") return OverwritePolicy::overwrite;
    if (name == "skip") return OverwritePolicy::skip;
    if (name == "rename") return OverwritePolicy::rename;
    return std::nullopt;
}

std::optional<VerifyMode> parse_verify_mode(std::string_view name)
{
    if (name == "quick") return VerifyMode::quick;
    if (name == "full") return VerifyMode::full;
    return std::nullopt;
}

std::string_view status_name(Status status)
{
    switch (status) {
    case Status::ok: return "ok";
    case Status::skipped: return "skipped";
    case Status::failed: return "failed";
    case Status::invalid: return "invalid";
    case Status::cancelled: return "cancelled";
    }
    return "unknown";
}

std::string_view container_extension(int format_flags)
{
    if (format_flags & APE_FORMAT_FLAG_AIFF) return ".aiff";
    if (format_flags & APE_FORMAT_FLAG_W64) return ".w64";
    if (format_flags & APE_FORMAT_FLAG_SND) return ".snd";
    if (format_flags & APE_FORMAT_FLAG_CAF) return ".caf";
    return ".wav";
}

std::expected<FileInfo, Error> read_info(const fs::path& ape_file)
{
    std::error_code ec;
    if (!fs::is_regular_file(ape_file, ec))
        return std::unexpected(make_error(errc::input_not_found, path_to_utf8(ape_file)));

    if (auto input_error = check_sdk_input(ape_file))
        return std::unexpected(*std::move(input_error));

    int error = APE_ERROR_SUCCESS;
    std::unique_ptr<APE::IAPEDecompress> decoder(
        CreateIAPEDecompress(ape_file.c_str(), &error, true, true, false));
    if (!decoder)
        return std::unexpected(make_error(error != APE_ERROR_SUCCESS ? error : APE_ERROR_UNDEFINED));

    using F = APE::IAPEInfo;
    auto get = [&](F::APE_INFO_FIELDS field) { return decoder->GetInfo(field); };

    FileInfo info;
    info.file_version = static_cast<int>(get(F::APE_INFO_FILE_VERSION));
    info.program_version = static_cast<int>(get(F::APE_INFO_PROGRAM_VERSION));
    info.compression_level = static_cast<int>(get(F::APE_INFO_COMPRESSION_LEVEL));
    info.format_flags = static_cast<int>(get(F::APE_INFO_FORMAT_FLAGS));
    info.sample_rate = static_cast<int>(get(F::APE_INFO_SAMPLE_RATE));
    info.bits_per_sample = static_cast<int>(get(F::APE_INFO_BITS_PER_SAMPLE));
    info.channels = static_cast<int>(get(F::APE_INFO_CHANNELS));
    // APE_DECOMPRESS_* 反映解碼範圍（APL 只涵蓋映像檔的一段），一般 APE 檔與 APE_INFO_* 相同
    info.total_blocks = get(F::APE_DECOMPRESS_TOTAL_BLOCKS);
    const bool is_apl = get(F::APE_INFO_APL) != 0;
    const bool ranged_link = is_apl && info.total_blocks < get(F::APE_INFO_TOTAL_BLOCKS);
    if (ranged_link)
        info.format_flags &= APE_FORMAT_FLAG_FLOATING_POINT;  // 區段由 SDK 產生 WAV 檔頭
    info.length_ms = get(F::APE_DECOMPRESS_LENGTH_MS);
    info.average_bitrate = get(F::APE_INFO_AVERAGE_BITRATE);
    info.wav_total_bytes = ranged_link ? get(F::APE_INFO_WAV_HEADER_BYTES) +
                                           info.total_blocks * get(F::APE_INFO_BLOCK_ALIGN)
                                       : get(F::APE_INFO_WAV_TOTAL_BYTES);
    info.ape_total_bytes = get(F::APE_INFO_APE_TOTAL_BYTES);
    info.floating_point = (info.format_flags & APE_FORMAT_FLAG_FLOATING_POINT) != 0;
    // 與 SDK VerifyFileW2 的判斷一致：3.98 以上且非 APL 才能快速驗證
    info.quick_verify_supported = info.file_version >= 3980 && !is_apl;
    info.container = container_extension(info.format_flags).substr(1);
    // RF64 在格式旗標上與 WAV 相同，由保存的原始檔頭判斷（解碼仍輸出 .wav，與 RF64 慣例一致）
    if (info.container == "wav" && get(F::APE_INFO_WAV_HEADER_BYTES) >= 4) {
        const auto header_bytes = get(F::APE_INFO_WAV_HEADER_BYTES);
        std::string header(static_cast<std::size_t>(header_bytes), '\0');
        if (decoder->GetInfo(F::APE_INFO_WAV_HEADER_DATA, reinterpret_cast<APE::int64>(header.data()), header_bytes) ==
                APE_ERROR_SUCCESS &&
            (header.starts_with("RF64") || header.starts_with("BW64")))
            info.container = "rf64";
    }
    if (info.program_version < 0)
        info.program_version = 0;
    return info;
}

OpResult encode_file(const fs::path& input, const fs::path& output, CompressionLevel level,
                     OverwritePolicy policy, const RunOptions& options, TagImport tag_import)
{
    // 先讀來源的中繼資料（只讀取，與編碼無關）；APE 標籤在 SDK 寫完暫存檔、改名之前附加
    std::optional<ImportedTags> imported;
    std::error_code ec;
    if (tag_import == TagImport::convert && fs::is_regular_file(input, ec))
        imported = read_import_tags(input);

    auto attach_tags = [&](const fs::path& temp) -> std::optional<Error> {
        if (!imported || imported->field_count() == 0)
            return std::nullopt;
        TagEdit edit;
        edit.set_text = imported->text;
        edit.set_binary = imported->binary;
        if (auto written = detail::write_tags_unchecked(temp, edit); !written)
            return make_error(errc::tag_write, written.error().message);
        return std::nullopt;
    };

    OpResult result = write_with_temp(input, output, policy, options,
                                      [&](const fs::path& temp, APE::CAPEProgressCallbackInfo* progress) {
                                          return CompressFileW2(input.c_str(), temp.c_str(),
                                                                std::to_underlying(level), progress,
                                                                clamp_threads(options.threads));
                                      },
                                      attach_tags);
    if (imported && result.status == Status::ok) {
        result.tag_import = TagImportReport{imported->source, static_cast<int>(imported->field_count()),
                                            std::move(imported->notes)};
    }
    return result;
}

// 交給 SDK 解碼或轉檔前的檢查：APL 安全檢查（5.5.3）、seek table 與標籤範圍（5.5.2）
std::optional<Error> check_input_safety(const fs::path& input)
{
    if (auto error = check_sdk_input(input))
        return error;
    std::error_code ec;
    if (fs::is_regular_file(input, ec)) {
        if (auto error = check_tag_region(input))
            return error;
        if (is_apl_path(input)) {
            if (const auto image = apl_image_path(input))
                return check_tag_region(*image);
        }
    }
    return std::nullopt;  // 找不到檔案由 precheck 回報
}

OpResult decode_file(const fs::path& input, const fs::path& output, OverwritePolicy policy,
                     const RunOptions& options)
{
    if (auto error = check_input_safety(input))
        return OpResult{Status::failed, output, *std::move(error), {}};
    return write_with_temp(input, output, policy, options,
                           [&](const fs::path& temp, APE::CAPEProgressCallbackInfo* progress) {
                               return DecompressFileW2(input.c_str(), temp.c_str(), progress,
                                                       clamp_threads(options.threads));
                           });
}

OpResult convert_file(const fs::path& input, const fs::path& output, CompressionLevel level,
                      OverwritePolicy policy, const RunOptions& options)
{
    if (auto error = check_input_safety(input))
        return OpResult{Status::failed, output, *std::move(error), {}};
    return write_with_temp(input, output, policy, options,
                           [&](const fs::path& temp, APE::CAPEProgressCallbackInfo* progress) {
                               return ConvertFileW2(input.c_str(), temp.c_str(),
                                                    std::to_underlying(level), progress,
                                                    clamp_threads(options.threads));
                           });
}

OpResult verify_file(const fs::path& input, VerifyMode mode, const RunOptions& options)
{
    if (options.stop.stop_requested())
        return failure(APE_ERROR_USER_STOPPED_PROCESSING);

    // seek table 不完整是檔案損毀，驗證結果為 invalid（不交給 SDK，避免越界讀取）
    std::error_code ec;
    std::optional<fs::path> linked_image;
    if (fs::is_regular_file(input, ec) && !validate_apl(input)) {
        linked_image = apl_image_path(input);
        if (auto seek_error = check_seek_table(linked_image ? *linked_image : input))
            return OpResult{Status::invalid, {}, *std::move(seek_error), mode};
    }

    const auto info = read_info(input);
    if (!info)
        return OpResult{Status::failed, {}, info.error(), mode};

    // 標籤範圍異常時 SDK 的完整驗證會回報不相干的錯誤（例如 input_file_too_small），直接判定為損毀
    if (auto region_error = check_tag_region(input))
        return OpResult{Status::invalid, {}, *std::move(region_error), mode};
    if (linked_image) {
        if (auto region_error = check_tag_region(*linked_image))
            return OpResult{Status::invalid, {}, *std::move(region_error), mode};
    }

    OpResult result;
    result.verify_mode_used =
        mode == VerifyMode::quick && info->quick_verify_supported ? VerifyMode::quick : VerifyMode::full;

    ProgressBridge bridge(options);
    const int code = VerifyFileW2(input.c_str(), bridge.info(), result.verify_mode_used == VerifyMode::quick,
                                  clamp_threads(options.threads));
    switch (code) {
    case APE_ERROR_SUCCESS:
        break;
    case APE_ERROR_USER_STOPPED_PROCESSING:
        result.status = Status::cancelled;
        result.error = make_error(code);
        break;
    case APE_ERROR_INVALID_CHECKSUM:
    case APE_ERROR_DECOMPRESSING_FRAME:
    case APE_ERROR_IO_READ:  // 檔案被截斷時，讀取音框資料會失敗
        result.status = Status::invalid;
        result.error = make_error(code);
        break;
    default:
        result.status = Status::failed;
        result.error = make_error(code);
        break;
    }
    return result;
}

// ---------------------------------------------------------------------------
// 檔案身分

std::optional<FileId> file_id(const fs::path& path)
{
    // FILE_FLAG_BACKUP_SEMANTICS 才能開啟資料夾；預設跟隨 junction／符號連結，取得的是最終目標
    HANDLE handle = CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES,
                                FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return std::nullopt;
    std::optional<FileId> result;
    // 磁碟區序號＋64 位元檔案索引（NTFS 上唯一；index 保留 128 位元空間）
    BY_HANDLE_FILE_INFORMATION info{};
    if (GetFileInformationByHandle(handle, &info)) {
        FileId id;
        id.volume = info.dwVolumeSerialNumber;
        const std::uint64_t index = (static_cast<std::uint64_t>(info.nFileIndexHigh) << 32) | info.nFileIndexLow;
        std::memcpy(id.index.data(), &index, sizeof(index));
        result = id;
    }
    CloseHandle(handle);
    return result;
}

void SourceSet::add(const fs::path& input)
{
    if (const auto id = file_id(input))
        ids_.insert(*id);
    // APL 的映像檔也是來源：SDK 解碼 APL 時讀取的是映像檔
    if (const auto image = apl_image_path(input)) {
        if (const auto id = file_id(*image))
            ids_.insert(*id);
    }
}

bool SourceSet::contains(const fs::path& path) const
{
    const auto id = file_id(path);
    return id && ids_.contains(*id);
}

namespace {

std::optional<std::wstring> output_key(const fs::path& path)
{
    std::error_code error;
    const auto absolute = fs::absolute(path, error);
    if (error)
        return std::nullopt;
    auto key = fs::weakly_canonical(absolute, error).make_preferred().native();
    if (error || key.empty())
        return std::nullopt;
    if (key.starts_with(L"\\\\?\\UNC\\"))
        key.replace(0, 8, L"\\\\");
    else if (key.starts_with(L"\\\\?\\") && key.size() > 5 && key[5] == L':')
        key.erase(0, 4);
    // 一般 Win32 路徑會忽略檔名結尾的空格與點；保守地合併這類目標。
    if (const auto end = key.find_last_not_of(L" ."); end != std::wstring::npos)
        key.resize(end + 1);
    return key;
}

} // namespace

bool OutputPlan::PathLess::operator()(const std::wstring& left, const std::wstring& right) const
{
    return CompareStringOrdinal(left.c_str(), -1, right.c_str(), -1, TRUE) == CSTR_LESS_THAN;
}

OutputPlan::OutputPlan(std::span<const fs::path> outputs, const SourceSet* sources) : errors_(outputs.size())
{
    std::map<std::wstring, std::size_t, PathLess> first_paths;
    std::map<FileId, std::size_t> first_ids;
    for (std::size_t i = 0; i < outputs.size(); ++i) {
        const auto& path = outputs[i];
        if (path.empty())
            continue;
        const auto key = output_key(path);
        if (!key) {
            errors_[i] = make_error(errc::output_directory, path_to_utf8(path));
            continue;
        }
        auto set_conflict = [&](std::size_t index) {
            const auto& destination = outputs[index];
            const int code = sources && sources->contains(destination) ? errc::output_is_source : errc::output_conflict;
            errors_[index] = make_error(code, path_to_utf8(destination));
        };
        const auto [first_path, new_path] = first_paths.try_emplace(*key, i);
        if (!new_path) {
            set_conflict(first_path->second);
            set_conflict(i);
        }
        paths_.insert(*key);
        if (const auto id = file_id(path)) {
            const auto [first_id, new_id] = first_ids.try_emplace(*id, i);
            if (!new_id) {
                set_conflict(first_id->second);
                set_conflict(i);
            }
            ids_.insert(*id);
        }
    }
}

bool OutputPlan::reserved(const fs::path& path) const
{
    const auto key = output_key(path);
    const auto id = file_id(path);
    return !key || paths_.contains(*key) || (id && ids_.contains(*id));
}

fs::path detail::make_staging_directory(const fs::path& destination, std::error_code& error)
{
    static std::atomic<std::uint64_t> counter{0};
    for (int attempt = 0; attempt < 100; ++attempt) {
        const auto directory = destination.parent_path() /
            std::format(L".apestudio-{}-{}.tmp", GetCurrentProcessId(), counter.fetch_add(1));
        if (fs::create_directory(directory, error))
            return directory;
        if (error && error != std::errc::file_exists)
            return {};
    }
    error = std::make_error_code(std::errc::file_exists);
    return {};
}

// ---------------------------------------------------------------------------
// 與 SDK 13.50 一致的檔名分類與 UTF-8 解碼

SdkFileKind sdk_file_kind(const fs::path& file)
{
    // CreateIAPEDecompress：從整個路徑字串的結尾往前找「.」（找不到時停在第一個字元），
    // 再以 StringIsEqual（towlower 逐字比對）與 ".apl"、".mac"、".ape" 比較到字串結尾
    const std::wstring& name = file.native();
    if (name.empty())
        return SdkFileKind::other;
    std::size_t pos = name.size();
    while (pos > 0 && (pos == name.size() || name[pos] != L'.'))
        --pos;
    const std::wstring_view extension = std::wstring_view(name).substr(pos);
    auto equals = [&](std::wstring_view expected) {
        return extension.size() == expected.size() &&
               std::ranges::equal(extension, expected, [](wchar_t a, wchar_t b) { return towlower(a) == towlower(b); });
    };
    if (equals(L".apl"))
        return SdkFileKind::apl;
    if (equals(L".mac") || equals(L".ape"))
        return SdkFileKind::ape;
    return SdkFileKind::other;
}

bool is_apl_path(const fs::path& file)
{
    return sdk_file_kind(file) == SdkFileKind::apl;
}

std::wstring sdk_utf8_to_wide(std::string_view text)
{
    // CAPECharacterHelper::GetUTFNFromUTF8 的逐位元組移植：只看前導位元組決定長度，不檢查延續位元組，
    // 無法以 16 位元表示的字碼改成 '?'。輸入在第一個 NUL 結束（SDK 以 strlen 計算長度）。
    if (const auto nul = text.find('\0'); nul != std::string_view::npos)
        text = text.substr(0, nul);
    const auto* p = reinterpret_cast<const unsigned char*>(text.data());
    const std::size_t length = text.size();

    std::size_t characters = 0;
    for (std::size_t index = 0; index < length;) {
        if ((p[index] & 0x80) == 0)
            index += 1;
        else if ((p[index] & 0xF0) == 0xF0)
            index += 4;
        else if ((p[index] & 0xE0) == 0xE0)
            index += 3;
        else
            index += 2;
        if (index > length)
            break;
        ++characters;
    }

    std::wstring result;
    result.reserve(characters);
    std::size_t index = 0;
    for (std::size_t c = 0; c < characters; ++c) {
        std::int64_t code = 0;
        if ((p[index] & 0x80) == 0) {
            code = p[index];
            index += 1;
        } else if ((p[index] & 0xF0) == 0xF0) {
            code = ((static_cast<std::int64_t>(p[index]) & 0x07) << 18) | ((static_cast<std::int64_t>(p[index + 1]) & 0x3F) << 12) |
                   ((static_cast<std::int64_t>(p[index + 2]) & 0x3F) << 6) | (static_cast<std::int64_t>(p[index + 3]) & 0x3F);
            index += 4;
        } else if ((p[index] & 0xE0) == 0xE0) {
            code = ((static_cast<std::int64_t>(p[index]) & 0x1F) << 12) | ((static_cast<std::int64_t>(p[index + 1]) & 0x3F) << 6) |
                   (static_cast<std::int64_t>(p[index + 2]) & 0x3F);
            index += 3;
        } else {
            code = ((static_cast<std::int64_t>(p[index]) & 0x3F) << 6) | (static_cast<std::int64_t>(p[index + 1]) & 0x3F);
            index += 2;
        }
        const auto ch = static_cast<wchar_t>(code);
        result.push_back(static_cast<std::int64_t>(ch) == code ? ch : L'?');
    }
    return result;
}

namespace {

// 嚴格的 UTF-8 檢查（拒絕過長編碼、代理字元與 BMP 以外的字元）。
// 通過檢查的字串，SDK 的寬鬆解碼與標準解碼結果相同；其餘一律拒絕，避免「檢查的路徑」與「SDK 開啟的路徑」不同。
bool is_strict_bmp_utf8(std::string_view text)
{
    const auto* p = reinterpret_cast<const unsigned char*>(text.data());
    const std::size_t n = text.size();
    auto cont = [&](std::size_t i) { return i < n && (p[i] & 0xC0) == 0x80; };
    for (std::size_t i = 0; i < n;) {
        const unsigned char c = p[i];
        if (c < 0x80) {
            ++i;
        } else if (c >= 0xC2 && c <= 0xDF) {
            if (!cont(i + 1))
                return false;
            i += 2;
        } else if (c >= 0xE0 && c <= 0xEF) {
            if (!cont(i + 1) || !cont(i + 2))
                return false;
            if (c == 0xE0 && p[i + 1] < 0xA0)
                return false;  // 過長編碼
            if (c == 0xED && p[i + 1] > 0x9F)
                return false;  // 代理字元
            i += 3;
        } else {
            return false;  // 0x80–0xC1 開頭、4 位元組以上（SDK 會改成 '?'）
        }
    }
    return true;
}

constexpr std::string_view kAplHeader = "[Monkey's Audio Image Link File]";
constexpr std::string_view kAplImageTag = "Image File=";
constexpr std::string_view kAplStartTag = "Start Block=";
constexpr std::string_view kAplFinishTag = "Finish Block=";

struct AplInspection {
    bool sdk_link = false;  // SDK 會把這個檔案當成連結檔
    fs::path image;         // SDK 實際開啟的映像檔（sdk_link 時）
};

// 依 SDK 13.50 CreateIAPEDecompress 與 CAPELink::ParseData 的解析方式預先檢查，避免其固定長度緩衝區溢位（規格 5.5.3）
std::expected<AplInspection, Error> inspect_apl(const fs::path& file)
{
    const bool by_name = is_apl_path(file);

    // SDK 只讀前 4096 位元組，並以第一個 NUL 為結尾
    std::string head;
    {
        std::ifstream in(file, std::ios::binary);
        if (!in) {
            if (by_name)
                return std::unexpected(make_error(errc::input_not_found, path_to_utf8(file)));
            return AplInspection{};
        }
        head.assign(4096, '\0');
        in.read(head.data(), static_cast<std::streamsize>(head.size()));
        head.resize(static_cast<std::size_t>(in.gcount()));
    }
    if (const auto nul = head.find('\0'); nul != std::string::npos)
        head.resize(nul);

    // 檔名不是 APL、內容也沒有連結檔頭：不是 APL
    if (!by_name && head.find(kAplHeader) == std::string::npos)
        return AplInspection{};

    constexpr std::size_t kMaxChars = MAX_PATH - 1;  // SDK 的緩衝區為 MAX_PATH（含結尾 NUL）
    auto invalid = [](std::string detail) { return std::unexpected(make_error(errc::invalid_apl, std::move(detail))); };

    const std::wstring& apl_path = file.native();
    if (apl_path.size() > kMaxChars)
        return invalid(std::string(tr("The APL file path is longer than 259 characters")));

    const auto tag = head.find(kAplImageTag);
    if (tag == std::string::npos)
        return AplInspection{};  // SDK 不會視為連結檔，也不會複製路徑；交由 SDK 回報格式錯誤

    const auto begin = tag + kAplImageTag.size();
    auto end = head.find_first_of("\r\n", begin);
    if (end == std::string::npos)
        end = head.size();
    const std::string image = head.substr(begin, end - begin);
    if (image.size() > kMaxChars)
        return invalid(trf("Image File= is {} bytes long; the limit is 259 bytes", image.size()));
    if (!is_strict_bmp_utf8(image))
        return invalid(std::string(tr("Image File= is not valid UTF-8, or contains characters the SDK cannot represent")));

    // 以下一律檢查 SDK 解碼後的字串，也就是 SDK 實際使用的路徑
    const std::wstring wide_image = sdk_utf8_to_wide(image);
    auto is_slash = [](wchar_t c) { return c == L'\\' || c == L'/'; };
    // 只限 Image File= 的值：拒絕 UNC 與裝置路徑（\\server\share、\\?\、\\.\、//server）及 NT 物件路徑（\??\）
    if ((wide_image.size() >= 2 && is_slash(wide_image[0]) && is_slash(wide_image[1])) ||
        (wide_image.size() >= 4 && is_slash(wide_image[0]) && wide_image[1] == L'?' && wide_image[2] == L'?' &&
         is_slash(wide_image[3])))
        return invalid(std::string(tr("Image File= must not be a network (UNC) or device path")));

    // 與 SDK 相同：映像檔名不含反斜線時，接在 APL 檔所在資料夾之後
    std::wstring combined = wide_image;
    if (wide_image.find(L'\\') == std::wstring::npos && apl_path.find(L'\\') != std::wstring::npos)
        combined = apl_path.substr(0, apl_path.rfind(L'\\') + 1) + wide_image;
    if (combined.size() > kMaxChars)
        return invalid(std::string(tr("The linked image file path is longer than 259 characters")));

    // SDK 只有在檔名規則為 .apl，且四個標記都存在時才當成連結檔
    AplInspection result;
    result.sdk_link = by_name && head.find(kAplHeader) != std::string::npos &&
                      head.find(kAplStartTag) != std::string::npos && head.find(kAplFinishTag) != std::string::npos;
    if (result.sdk_link)
        result.image = fs::path(combined);
    return result;
}

std::uint32_t load_le32(const unsigned char* p)
{
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

std::uint16_t load_le16(const unsigned char* p)
{
    return static_cast<std::uint16_t>(p[0] | (p[1] << 8));
}

} // namespace

std::optional<Error> validate_apl(const fs::path& file)
{
    if (auto inspection = inspect_apl(file); !inspection)
        return inspection.error();
    return std::nullopt;
}

std::optional<fs::path> apl_image_path(const fs::path& file)
{
    auto inspection = inspect_apl(file);
    if (!inspection || !inspection->sdk_link)
        return std::nullopt;
    return std::move(inspection->image);
}

std::optional<detail::ApeHeaderFacts> detail::read_ape_header(const fs::path& file)
{
    // 依 SDK 13.50 CAPEHeader::FindDescriptor／AnalyzeCurrent／AnalyzeOld 讀取相同位置的欄位
    std::ifstream in(file, std::ios::binary);
    if (!in)
        return std::nullopt;
    auto read_at = [&](std::int64_t offset, void* buffer, std::size_t size) -> std::size_t {
        in.clear();
        in.seekg(offset);
        if (!in)
            return 0;
        in.read(static_cast<char*>(buffer), static_cast<std::streamsize>(size));
        return static_cast<std::size_t>(in.gcount());
    };

    // FindDescriptor：略過 ID3v2 及至多 1 MiB 的填充，再搜尋 MAC 描述區塊。
    constexpr std::size_t kScan = 1024 * 1024;
    std::int64_t junk = 0;
    unsigned char id3[10]{};
    read_at(0, id3, sizeof(id3));
    if (id3[0] == 'I' && id3[1] == 'D' && id3[2] == '3') {
        const std::uint32_t length = ((id3[6] & 127u) << 21) | ((id3[7] & 127u) << 14) | ((id3[8] & 127u) << 7) | (id3[9] & 127u);
        const bool footer = (id3[5] & 16) != 0;
        junk = static_cast<std::int64_t>(length) + (footer ? 20 : 10);
        if (!footer) {
            char padding[4096];
            std::size_t remaining = kScan + 1;
            for (;;) {
                const auto count = read_at(junk, padding, std::min(sizeof(padding), remaining));
                if (count == 0)
                    return std::nullopt;
                const auto end = padding + count;
                const auto first = std::find_if(padding, end, [](char value) { return value != 0; });
                const auto zeros = static_cast<std::size_t>(first - padding);
                junk += static_cast<std::int64_t>(zeros);
                remaining -= zeros;
                if (first != end)
                    break;
                if (remaining == 0)
                    return std::nullopt;
            }
        }
    }
    // 一般檔案的描述區塊就在開頭：先讀 4 KB，找不到才讀完整的 1 MB 範圍
    std::vector<unsigned char> window(4096);
    window.resize(read_at(junk, window.data(), window.size()));
    if (window.size() < 4 ||
        !(window[0] == 'M' && window[1] == 'A' && window[2] == 'C' && (window[3] == ' ' || window[3] == 'F'))) {
        window.assign(kScan + 4, 0);
        window.resize(read_at(junk, window.data(), window.size()));
    }
    if (window.size() < 4)
        return std::nullopt;
    std::optional<std::size_t> found;
    for (std::size_t k = 0; k + 4 <= window.size() && k <= kScan; ++k) {
        if (window[k] == 'M' && window[k + 1] == 'A' && window[k + 2] == 'C' && (window[k + 3] == ' ' || window[k + 3] == 'F')) {
            found = k;
            break;
        }
    }
    if (!found)
        return std::nullopt;  // SDK 會回報不是 APE 檔
    junk += static_cast<std::int64_t>(*found);

    unsigned char common[6]{};
    if (read_at(junk, common, sizeof(common)) != sizeof(common))
        return std::nullopt;
    const int version = load_le16(&common[4]);

    ApeHeaderFacts facts;
    facts.junk_bytes = junk;
    facts.version = version;
    if (version >= 3980) {
        unsigned char descriptor[sizeof(APE::APE_DESCRIPTOR)]{};
        if (read_at(junk, descriptor, sizeof(descriptor)) != sizeof(descriptor))
            return std::nullopt;
        const std::uint32_t descriptor_bytes = load_le32(&descriptor[offsetof(APE::APE_DESCRIPTOR, nDescriptorBytes)]);
        const std::uint32_t seek_bytes = load_le32(&descriptor[offsetof(APE::APE_DESCRIPTOR, nSeekTableBytes)]);
        std::int64_t header_pos = junk + static_cast<std::int64_t>(sizeof(descriptor));
        if (static_cast<std::int64_t>(descriptor_bytes) - static_cast<std::int64_t>(sizeof(descriptor)) > 0)
            header_pos = junk + descriptor_bytes;
        unsigned char header[sizeof(APE::APE_HEADER)]{};
        if (read_at(header_pos, header, sizeof(header)) != sizeof(header))
            return std::nullopt;
        facts.total_frames = load_le32(&header[offsetof(APE::APE_HEADER, nTotalFrames)]);
        facts.seek_elements = static_cast<int>(seek_bytes / 4);
        // 與 SDK 的 APE_INFO_FILE_INFO 相同的計算：音訊資料（含原始檔尾端資料）的結尾位置
        auto field = [&](std::size_t offset) { return static_cast<std::int64_t>(load_le32(&descriptor[offset])); };
        const auto header_bytes = field(offsetof(APE::APE_DESCRIPTOR, nHeaderBytes));
        if (descriptor_bytes >= sizeof(descriptor) && header_bytes >= static_cast<std::int64_t>(sizeof(header))) {
            const auto frame_bytes =
                (static_cast<std::uint64_t>(field(offsetof(APE::APE_DESCRIPTOR, nAPEFrameDataBytesHigh))) << 32) |
                static_cast<std::uint64_t>(field(offsetof(APE::APE_DESCRIPTOR, nAPEFrameDataBytes)));
            const auto fixed_bytes = junk + descriptor_bytes + header_bytes + seek_bytes +
                field(offsetof(APE::APE_DESCRIPTOR, nHeaderDataBytes)) +
                field(offsetof(APE::APE_DESCRIPTOR, nTerminatingDataBytes));
            facts.audio_end = detail::checked_audio_end(fixed_bytes, frame_bytes);
        }
    } else {
        // APE_HEADER_OLD：cID[4]、nVersion、nCompressionLevel、nFormatFlags、nChannels、nSampleRate、
        // nHeaderBytes、nTerminatingBytes、nTotalFrames、nFinalFrameBlocks（共 32 位元組）
        unsigned char header[32]{};
        if (read_at(junk, header, sizeof(header)) != sizeof(header))
            return std::nullopt;
        const std::uint16_t flags = load_le16(&header[8]);
        facts.total_frames = load_le32(&header[24]);
        std::int64_t pos = junk + static_cast<std::int64_t>(sizeof(header));
        if (flags & APE_FORMAT_FLAG_HAS_PEAK_LEVEL)
            pos += 4;
        if (flags & APE_FORMAT_FLAG_HAS_SEEK_ELEMENTS) {
            unsigned char count[4]{};
            if (read_at(pos, count, sizeof(count)) != sizeof(count))
                return std::nullopt;
            facts.seek_elements = static_cast<std::int32_t>(load_le32(count));
        } else {
            facts.seek_elements = static_cast<int>(facts.total_frames);  // SDK 以 int 保存，超過 INT_MAX 時為負數
        }
    }
    return facts;
}

std::optional<Error> check_seek_table(const fs::path& file)
{
    // SDK 配置 nSeekTableElements 個項目，APE_INFO_SEEK_BYTE 卻只以 nTotalFrames 檢查索引（docs/sdk-issues.md）
    const auto facts = detail::read_ape_header(file);
    if (!facts)
        return std::nullopt;  // 開不了或不是 APE 的檔案由 SDK 回報
    if (facts->version < 3980 && facts->total_frames == 0)
        return std::nullopt;  // SDK 的 AnalyzeOld 會直接拒絕
    if (facts->seek_elements < 0 || facts->seek_elements < static_cast<std::int64_t>(facts->total_frames))
        return make_error(errc::invalid_seek_table, trf("{0} seek table entries for {1} frames: {2}", facts->seek_elements,
                                                        facts->total_frames, path_to_utf8(file)));
    if (facts->version >= 3980 && !facts->audio_end)
        return make_error(APE_ERROR_INVALID_INPUT_FILE, path_to_utf8(file));
    return std::nullopt;
}

std::optional<Error> check_sdk_input(const fs::path& file)
{
    auto inspection = inspect_apl(file);
    if (!inspection)
        return inspection.error();
    if (inspection->sdk_link) {
        std::error_code ec;
        if (fs::is_regular_file(inspection->image, ec))
            return check_seek_table(inspection->image);
        return std::nullopt;  // 映像檔不存在由 SDK 回報
    }
    if (sdk_file_kind(file) == SdkFileKind::ape)
        return check_seek_table(file);
    return std::nullopt;
}

OpResult write_file(const fs::path& output, const std::vector<unsigned char>& bytes, OverwritePolicy policy,
                    const SourceSet* sources, const OutputPlan* outputs)
{
    std::error_code ec;
    if (fs::exists(output, ec)) {
        if (fs::is_directory(output, ec))
            return failure(errc::output_directory, output, path_to_utf8(output));
        if (auto source = check_not_source({}, output, sources))
            return *std::move(source);
        if (policy == OverwritePolicy::fail)
            return failure(errc::output_exists, output, path_to_utf8(output));
        if (policy == OverwritePolicy::skip)
            return OpResult{Status::skipped, output, make_error(errc::output_exists, path_to_utf8(output)), {}};
    }
    const fs::path parent = output.parent_path();
    if (!parent.empty() && !fs::exists(parent, ec)) {
        fs::create_directories(parent, ec);
        if (ec)
            return failure(errc::output_directory, output, path_to_utf8(parent));
    }

    const auto directory = detail::make_staging_directory(output, ec);
    if (ec)
        return failure(errc::output_directory, output, path_to_utf8(parent));
    StagedOutput temp{directory, directory / L"output"};
    {
        std::ofstream out(temp.file, std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        out.close();
        if (!out)
            return temp.finish(failure(APE_ERROR_IO_WRITE, output), output);
    }
    return temp.finish(commit(temp.file, output, policy, {}, sources, outputs), output);
}

int logical_processor_count()
{
    return std::max(1, static_cast<int>(std::thread::hardware_concurrency()));
}

int plan_parallel_jobs(int requested_jobs, int threads_per_job, int logical_processors)
{
    const int threads = std::max(1, threads_per_job);
    const int cap = std::max(1, std::max(1, logical_processors) / threads);
    return requested_jobs <= 0 ? cap : std::min(requested_jobs, cap);
}

std::string to_utf8(std::wstring_view text)
{
    if (text.empty())
        return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0,
                                         nullptr, nullptr);
    std::string result(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), size, nullptr,
                        nullptr);
    return result;
}

std::string path_to_utf8(const fs::path& path)
{
    return to_utf8(path.native());
}

std::wstring from_utf8(std::string_view text)
{
    if (text.empty())
        return {};
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring result(static_cast<std::size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), size);
    return result;
}

std::string_view sdk_version()
{
#define APE_STUDIO_STR2(x) #x
#define APE_STUDIO_STR(x) APE_STUDIO_STR2(x)
    return APE_STUDIO_STR(APE_VERSION_MAJOR) "." APE_STUDIO_STR(APE_VERSION_REVISION);
}

} // namespace ape
