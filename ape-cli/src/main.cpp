// ape-studio-cli 原型：只實作 info 與 encode，用來驗證 MACLib 整合。

#include "ape/core.h"

#include <cstdio>
#include <filesystem>
#include <print>
#include <span>
#include <string>
#include <string_view>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace {

// 結束代碼：0 成功、1 執行失敗、2 參數錯誤
constexpr int kExitOk = 0;
constexpr int kExitFailure = 1;
constexpr int kExitUsage = 2;

std::string to_utf8(std::wstring_view text)
{
    if (text.empty())
        return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                                         nullptr, 0, nullptr, nullptr);
    std::string result(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), size,
                        nullptr, nullptr);
    return result;
}

std::string path_utf8(const std::filesystem::path& path)
{
    return to_utf8(path.native());
}

void print_usage()
{
    std::println("APE Studio CLI {}（Monkey's Audio SDK {}）", APE_STUDIO_VERSION, ape::sdk_version());
    std::println("用法：");
    std::println("  ape-studio-cli info <檔案.ape>");
    std::println("  ape-studio-cli encode <輸入.wav> <輸出.ape> [--level fast|normal|high|extra-high|insane]");
}

int run_info(std::span<wchar_t*> args)
{
    if (args.size() != 1) {
        print_usage();
        return kExitUsage;
    }
    const std::filesystem::path file(args[0]);
    const auto info = ape::read_info(file);
    if (!info) {
        std::println(stderr, "錯誤：無法讀取 {}：{}（代碼 {}）", path_utf8(file), info.error().message,
                     info.error().code);
        return kExitFailure;
    }

    const double ratio = info->wav_total_bytes > 0
        ? 100.0 * static_cast<double>(info->ape_total_bytes) / static_cast<double>(info->wav_total_bytes)
        : 0.0;
    std::println("檔案          {}", path_utf8(file));
    std::println("APE 版本      {}.{:02}", info->file_version / 1000, (info->file_version % 1000) / 10);
    std::println("壓縮等級      {}（{}）", ape::compression_level_name(info->compression_level),
                 info->compression_level);
    std::println("取樣率        {} Hz", info->sample_rate);
    std::println("位元深度      {} bit{}", info->bits_per_sample, info->floating_point ? "（浮點）" : "");
    std::println("聲道數        {}", info->channels);
    std::println("長度          {:.3f} 秒", static_cast<double>(info->length_ms) / 1000.0);
    std::println("位元率        {} kbps", info->average_bitrate);
    std::println("原始大小      {} 位元組", info->wav_total_bytes);
    std::println("壓縮後大小    {} 位元組", info->ape_total_bytes);
    std::println("壓縮比例      {:.2f}%", ratio);
    return kExitOk;
}

int run_encode(std::span<wchar_t*> args)
{
    if (args.size() != 2 && args.size() != 4) {
        print_usage();
        return kExitUsage;
    }
    auto level = ape::CompressionLevel::normal;
    if (args.size() == 4) {
        if (std::wstring_view(args[2]) != L"--level") {
            print_usage();
            return kExitUsage;
        }
        const auto parsed = ape::parse_compression_level(to_utf8(args[3]));
        if (!parsed) {
            std::println(stderr, "錯誤：未知的壓縮等級 {}", to_utf8(args[3]));
            return kExitUsage;
        }
        level = *parsed;
    }

    const std::filesystem::path input(args[0]);
    const std::filesystem::path output(args[1]);
    if (std::filesystem::exists(output)) {
        std::println(stderr, "錯誤：輸出檔已存在，不覆寫：{}", path_utf8(output));
        return kExitFailure;
    }

    if (const auto result = ape::encode_file(input, output, level); !result) {
        std::println(stderr, "錯誤：編碼失敗：{}（代碼 {}）", result.error().message, result.error().code);
        std::error_code ignored;
        std::filesystem::remove(output, ignored);
        return kExitFailure;
    }
    std::println("完成：{} -> {}", path_utf8(input), path_utf8(output));
    return kExitOk;
}

} // namespace

int wmain(int argc, wchar_t* argv[])
{
    SetConsoleOutputCP(CP_UTF8);

    std::span<wchar_t*> args(argv, static_cast<size_t>(argc));
    if (args.size() < 2) {
        print_usage();
        return kExitUsage;
    }
    const std::wstring_view command(args[1]);
    const auto rest = args.subspan(2);
    if (command == L"info")
        return run_info(rest);
    if (command == L"encode")
        return run_encode(rest);
    if (command == L"version") {
        std::println("{}", APE_STUDIO_VERSION);
        return kExitOk;
    }
    print_usage();
    return command == L"help" ? kExitOk : kExitUsage;
}
