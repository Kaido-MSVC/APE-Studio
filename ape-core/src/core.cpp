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
#include <format>
#include <fstream>
#include <memory>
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

// 在輸出資料夾建立唯一的暫存檔名；成功後才改名為正式檔名，失敗或取消時刪除。
fs::path temp_path_for(const fs::path& final_path)
{
    static std::atomic<unsigned> counter{0};
    const auto name = std::format(L".{}.apestudio-{}-{}.tmp", final_path.filename().native(),
                                  GetCurrentProcessId(), counter.fetch_add(1));
    return final_path.parent_path() / name;
}

void remove_quietly(const fs::path& path)
{
    std::error_code ignored;
    fs::remove(path, ignored);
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
        if (fs::equivalent(input, output, ec))
            return failure(errc::output_same_as_input, output);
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
OpResult commit(const fs::path& temp, const fs::path& final_path, OverwritePolicy policy)
{
    OpResult result;
    result.output = final_path;

    if (policy == OverwritePolicy::overwrite) {
        if (MoveFileExW(temp.c_str(), final_path.c_str(), MOVEFILE_REPLACE_EXISTING))
            return result;
        remove_quietly(temp);
        return failure(errc::commit_output, final_path, trf("Win32 error {}", GetLastError()));
    }

    // 其餘政策不取代既有檔案；MoveFileExW 不帶 REPLACE_EXISTING 時，目的檔存在會直接失敗，
    // 可避免兩個平行工作寫到同一檔名時互相覆蓋。
    for (int n = 0; n < 10000; ++n) {
        const fs::path candidate = n == 0 ? final_path : numbered_name(final_path, n);
        if (MoveFileExW(temp.c_str(), candidate.c_str(), 0)) {
            result.output = candidate;
            return result;
        }
        const DWORD error = GetLastError();
        if (error != ERROR_ALREADY_EXISTS && error != ERROR_FILE_EXISTS) {
            remove_quietly(temp);
            return failure(errc::commit_output, final_path, trf("Win32 error {}", error));
        }
        if (policy != OverwritePolicy::rename)
            break;
    }

    remove_quietly(temp);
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

    const fs::path temp = temp_path_for(output);
    ProgressBridge bridge(options);
    int code = run_sdk(temp, bridge.info());
    if (code == APE_ERROR_SUCCESS) {
        if (options.stop.stop_requested()) {
            code = APE_ERROR_USER_STOPPED_PROCESSING;
        } else if (auto error = post(temp)) {
            remove_quietly(temp);
            return OpResult{Status::failed, output, *std::move(error), {}};
        }
    }
    if (code != APE_ERROR_SUCCESS) {
        remove_quietly(temp);
        if (code == APE_ERROR_SKIPPED) {
            OpResult skipped;
            skipped.status = Status::skipped;
            skipped.output = output;
            skipped.error = make_error(code);
            return skipped;
        }
        return failure(code, output);
    }
    return commit(temp, output, policy);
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

    if (auto apl_error = validate_apl(ape_file))
        return std::unexpected(*std::move(apl_error));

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
    info.length_ms = get(F::APE_DECOMPRESS_LENGTH_MS);
    info.average_bitrate = get(F::APE_INFO_AVERAGE_BITRATE);
    info.wav_total_bytes = get(F::APE_INFO_WAV_TOTAL_BYTES);
    info.ape_total_bytes = get(F::APE_INFO_APE_TOTAL_BYTES);
    info.floating_point = (info.format_flags & APE_FORMAT_FLAG_FLOATING_POINT) != 0;
    // 與 SDK VerifyFileW2 的判斷一致：3.98 以上且非 APL 才能快速驗證
    info.quick_verify_supported = info.file_version >= 3980 && get(F::APE_INFO_APL) == 0;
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

// 交給 SDK 解碼或轉檔前的檢查：APL 安全檢查（5.5.3）與標籤範圍（5.5.2）
std::optional<Error> check_input_safety(const fs::path& input)
{
    if (auto error = validate_apl(input))
        return error;
    std::error_code ec;
    if (fs::is_regular_file(input, ec))
        return check_tag_region(input);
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

    const auto info = read_info(input);
    if (!info)
        return OpResult{Status::failed, {}, info.error(), mode};

    // 標籤範圍異常時 SDK 的完整驗證會回報不相干的錯誤（例如 input_file_too_small），直接判定為損毀
    if (auto region_error = check_tag_region(input))
        return OpResult{Status::invalid, {}, *std::move(region_error), mode};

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

bool is_apl_path(const fs::path& file)
{
    std::wstring extension = file.extension().native();
    CharLowerBuffW(extension.data(), static_cast<DWORD>(extension.size()));
    return extension == L".apl";
}

// 依 SDK 13.50 CAPELink::ParseData 的解析方式預先檢查，避免其固定長度緩衝區溢位（規格 5.5.3）
std::optional<Error> validate_apl(const fs::path& file)
{
    if (!is_apl_path(file))
        return std::nullopt;

    constexpr std::size_t kMaxChars = MAX_PATH - 1;  // SDK 的緩衝區為 MAX_PATH（含結尾 NUL）
    auto invalid = [](std::string detail) { return make_error(errc::invalid_apl, std::move(detail)); };

    const std::wstring& apl_path = file.native();
    if (apl_path.size() > kMaxChars)
        return invalid(std::string(tr("The APL file path is longer than 259 characters")));

    // SDK 只讀前 4096 位元組，並以第一個 NUL 為結尾
    std::ifstream in(file, std::ios::binary);
    if (!in)
        return make_error(errc::input_not_found, path_to_utf8(file));
    std::string head(4096, '\0');
    in.read(head.data(), static_cast<std::streamsize>(head.size()));
    head.resize(static_cast<std::size_t>(in.gcount()));
    if (const auto nul = head.find('\0'); nul != std::string::npos)
        head.resize(nul);

    constexpr std::string_view kImageTag = "Image File=";
    const auto tag = head.find(kImageTag);
    if (tag == std::string::npos)
        return std::nullopt;  // SDK 不會視為連結檔，也不會複製路徑；交由 SDK 回報格式錯誤

    const auto begin = tag + kImageTag.size();
    auto end = head.find_first_of("\r\n", begin);
    if (end == std::string::npos)
        end = head.size();
    const std::string image = head.substr(begin, end - begin);
    if (image.size() > kMaxChars)
        return invalid(trf("Image File= is {} bytes long; the limit is 259 bytes", image.size()));

    // 只限 Image File= 的值：拒絕 UNC 與裝置路徑（\\server\share、\\?\、\\.\、//server）
    auto is_slash = [](char c) { return c == '\\' || c == '/'; };
    if (image.size() >= 2 && is_slash(image[0]) && is_slash(image[1]))
        return invalid(std::string(tr("Image File= must not be a network (UNC) or device path")));

    // 與 SDK 相同：映像檔名不含反斜線時，接在 APL 檔所在資料夾之後
    const std::wstring wide_image = from_utf8(image);
    std::wstring combined = wide_image;
    if (wide_image.find(L'\\') == std::wstring::npos && apl_path.find(L'\\') != std::wstring::npos)
        combined = apl_path.substr(0, apl_path.rfind(L'\\') + 1) + wide_image;
    if (combined.size() > kMaxChars)
        return invalid(std::string(tr("The linked image file path is longer than 259 characters")));
    return std::nullopt;
}

OpResult write_file(const fs::path& output, const std::vector<unsigned char>& bytes, OverwritePolicy policy)
{
    std::error_code ec;
    if (fs::exists(output, ec)) {
        if (fs::is_directory(output, ec))
            return failure(errc::output_directory, output, path_to_utf8(output));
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

    const fs::path temp = temp_path_for(output);
    {
        std::ofstream out(temp, std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!out) {
            out.close();
            remove_quietly(temp);
            return failure(APE_ERROR_IO_WRITE, output);
        }
    }
    return commit(temp, output, policy);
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
