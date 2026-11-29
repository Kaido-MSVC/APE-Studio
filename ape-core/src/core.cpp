#include "ape/core.h"

// Monkey's Audio SDK
#include "All.h"
#include "MACLib.h"

#include <array>
#include <memory>
#include <utility>

namespace ape {
namespace {

std::string error_message(int code)
{
    switch (code) {
    case APE_ERROR_SUCCESS: return "成功";
    case APE_ERROR_IO_READ: return "讀取檔案失敗";
    case APE_ERROR_IO_WRITE: return "寫入檔案失敗";
    case APE_ERROR_INVALID_INPUT_FILE: return "無效的輸入檔";
    case APE_ERROR_INVALID_OUTPUT_FILE: return "無法建立輸出檔";
    case APE_ERROR_INPUT_FILE_TOO_LARGE: return "輸入檔過大";
    case APE_ERROR_INPUT_FILE_UNSUPPORTED_BIT_DEPTH: return "不支援的位元深度";
    case APE_ERROR_INPUT_FILE_UNSUPPORTED_SAMPLE_RATE: return "不支援的取樣率";
    case APE_ERROR_INPUT_FILE_UNSUPPORTED_CHANNEL_COUNT: return "不支援的聲道數";
    case APE_ERROR_INPUT_FILE_TOO_SMALL: return "輸入檔過小";
    case APE_ERROR_INVALID_CHECKSUM: return "檢查碼不符";
    case APE_ERROR_DECOMPRESSING_FRAME: return "解壓縮音框失敗";
    case APE_ERROR_UNSUPPORTED_FILE_TYPE: return "不支援的檔案類型";
    case APE_ERROR_UNSUPPORTED_FILE_VERSION: return "不支援的檔案版本";
    case APE_ERROR_OPENING_FILE_IN_USE: return "檔案使用中";
    case APE_ERROR_INSUFFICIENT_MEMORY: return "記憶體不足";
    case APE_ERROR_USER_STOPPED_PROCESSING: return "已取消";
    case APE_ERROR_BAD_PARAMETER: return "參數錯誤";
    default: return "未知錯誤";
    }
}

Error make_error(int code)
{
    return Error{code, error_message(code)};
}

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

} // namespace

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

std::expected<FileInfo, Error> read_info(const std::filesystem::path& ape_file)
{
    int error = APE_ERROR_SUCCESS;
    std::unique_ptr<APE::IAPEDecompress> decoder(
        CreateIAPEDecompress(ape_file.c_str(), &error, true, true, false));
    if (!decoder)
        return std::unexpected(make_error(error != APE_ERROR_SUCCESS ? error : APE_ERROR_UNDEFINED));

    using F = APE::IAPEInfo;
    auto get = [&](F::APE_INFO_FIELDS field) { return decoder->GetInfo(field); };

    FileInfo info;
    info.file_version = static_cast<int>(get(F::APE_INFO_FILE_VERSION));
    info.compression_level = static_cast<int>(get(F::APE_INFO_COMPRESSION_LEVEL));
    info.format_flags = static_cast<int>(get(F::APE_INFO_FORMAT_FLAGS));
    info.sample_rate = static_cast<int>(get(F::APE_INFO_SAMPLE_RATE));
    info.bits_per_sample = static_cast<int>(get(F::APE_INFO_BITS_PER_SAMPLE));
    info.channels = static_cast<int>(get(F::APE_INFO_CHANNELS));
    info.total_blocks = get(F::APE_INFO_TOTAL_BLOCKS);
    info.length_ms = get(F::APE_INFO_LENGTH_MS);
    info.average_bitrate = get(F::APE_INFO_AVERAGE_BITRATE);
    info.wav_total_bytes = get(F::APE_INFO_WAV_TOTAL_BYTES);
    info.ape_total_bytes = get(F::APE_INFO_APE_TOTAL_BYTES);
    info.floating_point = (info.format_flags & APE_FORMAT_FLAG_FLOATING_POINT) != 0;
    return info;
}

std::expected<void, Error> encode_file(const std::filesystem::path& input,
                                       const std::filesystem::path& output,
                                       CompressionLevel level,
                                       int threads)
{
    const int result = CompressFileW2(input.c_str(), output.c_str(),
                                      std::to_underlying(level), nullptr, threads);
    if (result != APE_ERROR_SUCCESS)
        return std::unexpected(make_error(result));
    return {};
}

std::string_view sdk_version()
{
#define APE_STUDIO_STR2(x) #x
#define APE_STUDIO_STR(x) APE_STUDIO_STR2(x)
    return APE_STUDIO_STR(APE_VERSION_MAJOR) "." APE_STUDIO_STR(APE_VERSION_REVISION);
}

} // namespace ape
