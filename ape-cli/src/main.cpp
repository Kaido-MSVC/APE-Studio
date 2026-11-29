// ape-studio-cli：APE Studio 命令列工具。所有編解碼工作都透過 ape-core 處理。

#include "ape/batch.h"
#include "ape/core.h"
#include "ape/json.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <expected>
#include <filesystem>
#include <format>
#include <map>
#include <mutex>
#include <optional>
#include <print>
#include <set>
#include <span>
#include <stop_token>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <io.h>

namespace fs = std::filesystem;

namespace {

// 結束代碼（docs/cli.md）
constexpr int kExitOk = 0;
constexpr int kExitFailure = 1;
constexpr int kExitUsage = 2;
constexpr int kExitInvalid = 3;
constexpr int kExitCancelled = 130;

std::stop_source g_stop;

BOOL WINAPI on_console_ctrl(DWORD type)
{
    if (type == CTRL_C_EVENT || type == CTRL_BREAK_EVENT || type == CTRL_CLOSE_EVENT) {
        g_stop.request_stop();
        return TRUE;  // 讓工作自行結束並清理暫存檔
    }
    return FALSE;
}

enum class Command { encode, decode, convert, verify, info };

struct CommandSpec {
    std::string_view name;
    Command command;
    bool has_output;
    bool has_level;
    bool has_mode;
};

constexpr CommandSpec kCommands[] = {
    {"encode", Command::encode, true, true, false},
    {"decode", Command::decode, true, false, false},
    {"convert", Command::convert, true, true, false},
    {"verify", Command::verify, false, false, true},
    {"info", Command::info, false, false, false},
};

const CommandSpec* find_command(std::string_view name)
{
    for (const auto& spec : kCommands) {
        if (spec.name == name)
            return &spec;
    }
    return nullptr;
}

struct Options {
    std::vector<fs::path> inputs;
    std::optional<fs::path> output;
    ape::CompressionLevel level = ape::CompressionLevel::normal;
    ape::OverwritePolicy policy = ape::OverwritePolicy::fail;
    ape::VerifyMode mode = ape::VerifyMode::full;
    int jobs = 0;  // 0 = 自動
    int threads = 1;
    bool json = false;
    bool recursive = false;
};

struct UsageError {
    std::string message;
};

void print_help(std::string_view topic = {})
{
    std::println("APE Studio CLI {}（Monkey's Audio SDK {}）", APE_STUDIO_VERSION, ape::sdk_version());
    std::println();
    if (topic.empty()) {
        std::println("用法：ape-studio-cli <子命令> [選項] <輸入...>");
        std::println();
        std::println("子命令：");
        std::println("  encode   未壓縮音訊（WAV、AIFF、W64、SND、CAF）轉 APE");
        std::println("  decode   APE 還原為原始容器格式");
        std::println("  convert  APE 重新壓縮或變更壓縮等級（保留標籤）");
        std::println("  verify   驗證 APE 檔案完整性");
        std::println("  info     顯示 APE 檔案資訊");
        std::println("  help     顯示說明（help <子命令> 顯示該子命令的選項）");
        std::println("  version  顯示版本");
        std::println();
        std::println("輸入可以是檔案或資料夾；資料夾只處理對應副檔名的檔案，加 -r 包含子資料夾。");
        std::println("結束代碼：0 成功、1 有項目失敗、2 參數錯誤、3 驗證未通過、130 已取消。");
        return;
    }

    const CommandSpec* spec = find_command(topic);
    if (!spec) {
        std::println("未知的子命令：{}", topic);
        return;
    }
    std::println("用法：ape-studio-cli {} [選項] <輸入...>", spec->name);
    std::println();
    std::println("選項：");
    if (spec->has_output) {
        std::println("  -o, --output <路徑>     輸出檔（單一輸入檔時）或輸出資料夾。");
        std::println("                          省略時輸出到輸入檔旁{}", spec->command == Command::convert ? "（convert 必須指定）" : "");
        std::println("  --overwrite <政策>      fail（預設）、overwrite、skip、rename");
    }
    if (spec->has_level)
        std::println("  -l, --level <等級>      fast、normal（預設）、high、extra-high、insane");
    if (spec->has_mode)
        std::println("  --mode <模式>           full（預設，完整解碼）、quick（MD5，舊檔自動改用 full）");
    if (spec->command != Command::info) {
        std::println("  -j, --jobs <數量>       同時處理的檔案數（預設自動）");
        std::println("  -t, --threads <數量>    每個檔案使用的 SDK 執行緒數（預設 1，上限 32）");
        std::println("                          平行數 × 執行緒數不超過邏輯處理器數，超過時自動減少平行數");
    }
    std::println("  -r, --recursive         輸入資料夾時包含子資料夾");
    std::println("  --json                  以 JSON 輸出結果（UTF-8，輸出到標準輸出）");
}

std::optional<int> parse_int(std::string_view text)
{
    int value = 0;
    const auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (ec != std::errc() || ptr != text.data() + text.size())
        return std::nullopt;
    return value;
}

std::expected<Options, UsageError> parse_options(const CommandSpec& spec, std::span<wchar_t*> args)
{
    Options options;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::wstring_view raw(args[i]);
        if (raw.size() < 2 || raw[0] != L'-') {
            options.inputs.emplace_back(raw);
            continue;
        }
        if (raw == L"--") {
            for (++i; i < args.size(); ++i)
                options.inputs.emplace_back(args[i]);
            break;
        }

        std::string name = ape::to_utf8(raw);
        std::optional<std::string> inline_value;
        if (const auto eq = name.find('='); eq != std::string::npos) {
            inline_value = name.substr(eq + 1);
            name.resize(eq);
        }
        auto take_value = [&]() -> std::expected<std::wstring, UsageError> {
            if (inline_value)
                return ape::from_utf8(*inline_value);
            if (i + 1 >= args.size())
                return std::unexpected(UsageError{std::format("選項 {} 需要一個值", name)});
            return std::wstring(args[++i]);
        };
        auto take_text = [&]() -> std::expected<std::string, UsageError> {
            auto value = take_value();
            if (!value)
                return std::unexpected(value.error());
            return ape::to_utf8(*value);
        };
        auto take_count = [&](int minimum, int maximum) -> std::expected<int, UsageError> {
            auto text = take_text();
            if (!text)
                return std::unexpected(text.error());
            const auto number = parse_int(*text);
            if (!number || *number < minimum || *number > maximum)
                return std::unexpected(UsageError{std::format("{} 的值必須是 {}～{} 的整數：{}", name, minimum, maximum, *text)});
            return *number;
        };

        if (name == "--json") {
            options.json = true;
        } else if (name == "-r" || name == "--recursive") {
            options.recursive = true;
        } else if (spec.has_output && (name == "-o" || name == "--output")) {
            auto value = take_value();
            if (!value)
                return std::unexpected(value.error());
            options.output = fs::path(*value);
        } else if (spec.has_output && name == "--overwrite") {
            auto value = take_text();
            if (!value)
                return std::unexpected(value.error());
            const auto policy = ape::parse_overwrite_policy(*value);
            if (!policy)
                return std::unexpected(UsageError{std::format("未知的覆寫政策：{}", *value)});
            options.policy = *policy;
        } else if (spec.has_level && (name == "-l" || name == "--level")) {
            auto value = take_text();
            if (!value)
                return std::unexpected(value.error());
            const auto level = ape::parse_compression_level(*value);
            if (!level)
                return std::unexpected(UsageError{std::format("未知的壓縮等級：{}", *value)});
            options.level = *level;
        } else if (spec.has_mode && name == "--mode") {
            auto value = take_text();
            if (!value)
                return std::unexpected(value.error());
            const auto mode = ape::parse_verify_mode(*value);
            if (!mode)
                return std::unexpected(UsageError{std::format("未知的驗證模式：{}", *value)});
            options.mode = *mode;
        } else if (spec.command != Command::info && (name == "-j" || name == "--jobs")) {
            auto value = take_count(1, 256);
            if (!value)
                return std::unexpected(value.error());
            options.jobs = *value;
        } else if (spec.command != Command::info && (name == "-t" || name == "--threads")) {
            auto value = take_count(1, 32);
            if (!value)
                return std::unexpected(value.error());
            options.threads = *value;
        } else {
            return std::unexpected(UsageError{std::format("{} 不支援選項 {}", spec.name, name)});
        }
    }

    if (options.inputs.empty())
        return std::unexpected(UsageError{"沒有指定輸入檔"});
    if (spec.command == Command::convert && !options.output)
        return std::unexpected(UsageError{"convert 必須以 -o 指定輸出檔或輸出資料夾，避免覆寫來源檔"});
    return options;
}

// ---------------------------------------------------------------------------
// 輸入展開與輸出路徑

struct Task {
    fs::path input;
    fs::path relative;  // 相對於輸入資料夾的路徑（輸入為檔案時只有檔名）
    fs::path output;
    std::optional<ape::Error> setup_error;
    ape::OpResult result;
    std::int64_t elapsed_ms = 0;
    bool started = false;
};

std::wstring lower(std::wstring text)
{
    CharLowerBuffW(text.data(), static_cast<DWORD>(text.size()));
    return text;
}

bool has_extension(const fs::path& path, std::span<const std::wstring_view> extensions)
{
    const std::wstring ext = lower(path.extension().native());
    return std::ranges::find(extensions, std::wstring_view(ext)) != extensions.end();
}

constexpr std::wstring_view kAudioExtensions[] = {L".wav", L".wave", L".rf64", L".aif", L".aiff", L".aifc",
                                                   L".w64", L".snd", L".au", L".caf"};
constexpr std::wstring_view kApeExtensions[] = {L".ape"};

std::vector<Task> expand_inputs(const Options& options, Command command)
{
    const std::span<const std::wstring_view> extensions =
        command == Command::encode ? std::span<const std::wstring_view>(kAudioExtensions)
                                   : std::span<const std::wstring_view>(kApeExtensions);
    std::vector<Task> tasks;
    std::set<std::wstring> seen;  // 重複項目只處理一次

    auto add = [&](const fs::path& file, fs::path relative) {
        std::error_code ec;
        const fs::path canonical = fs::weakly_canonical(file, ec);
        if (!seen.insert(lower((ec ? file : canonical).native())).second)
            return;
        tasks.push_back(Task{file, std::move(relative), {}, {}, {}, 0, false});
    };

    for (const fs::path& input : options.inputs) {
        std::error_code ec;
        if (fs::is_directory(input, ec)) {
            std::vector<fs::path> files;
            auto collect = [&](auto&& iterator) {
                for (const auto& entry : iterator) {
                    if (entry.is_regular_file(ec) && has_extension(entry.path(), extensions))
                        files.push_back(entry.path());
                }
            };
            if (options.recursive)
                collect(fs::recursive_directory_iterator(input, fs::directory_options::skip_permission_denied, ec));
            else
                collect(fs::directory_iterator(input, fs::directory_options::skip_permission_denied, ec));
            std::ranges::sort(files);
            for (const auto& file : files)
                add(file, file.lexically_relative(input));
        } else {
            add(input, input.filename());
            if (!fs::exists(input, ec))
                tasks.back().setup_error = ape::make_error(ape::errc::input_not_found, ape::path_to_utf8(input));
        }
    }
    return tasks;
}

bool looks_like_directory(const fs::path& path)
{
    const auto& native = path.native();
    std::error_code ec;
    return fs::is_directory(path, ec) || (!native.empty() && (native.back() == L'\\' || native.back() == L'/'));
}

void assign_outputs(std::vector<Task>& tasks, const Options& options, Command command)
{
    const bool single_file_input =
        tasks.size() == 1 && options.inputs.size() == 1 && !fs::is_directory(options.inputs.front());
    const bool output_is_file = options.output && single_file_input && !looks_like_directory(*options.output);

    for (Task& task : tasks) {
        if (task.setup_error)
            continue;

        std::wstring extension = L".ape";
        if (command == Command::decode) {
            const auto info = ape::read_info(task.input);
            if (!info) {
                task.setup_error = info.error();
                continue;
            }
            extension = ape::from_utf8(ape::container_extension(info->format_flags));
        }

        if (output_is_file) {
            task.output = *options.output;
        } else if (options.output) {
            task.output = *options.output / task.relative.parent_path() / task.relative.stem();
            task.output += extension;
        } else {
            task.output = task.input;
            task.output.replace_extension(extension);
        }
    }
}

// ---------------------------------------------------------------------------
// 輸出

std::string version_text(int version_x1000)
{
    if (version_x1000 <= 0)
        return "不明";
    return std::format("{}.{:02}", version_x1000 / 1000, (version_x1000 % 1000) / 10);
}

void write_error(ape::JsonWriter& json, const std::optional<ape::Error>& error)
{
    json.key("error");
    if (!error) {
        json.null();
        return;
    }
    json.begin_object()
        .field("code", error->code)
        .field("id", std::string_view(error->id))
        .field("message", std::string_view(error->message))
        .end_object();
}

void write_info_json(ape::JsonWriter& json, const ape::FileInfo& info)
{
    const double ratio = info.wav_total_bytes > 0
        ? static_cast<double>(info.ape_total_bytes) / static_cast<double>(info.wav_total_bytes)
        : 0.0;
    json.key("info").begin_object()
        .field("format_version", version_text(info.file_version))
        .field("format_version_raw", info.file_version)
        .field("program_version", info.program_version > 0 ? version_text(info.program_version) : std::string())
        .field("program_version_raw", info.program_version)
        .field("compression_level", ape::compression_level_name(info.compression_level))
        .field("compression_level_raw", info.compression_level)
        .field("container", info.container)
        .field("sample_rate", info.sample_rate)
        .field("bits_per_sample", info.bits_per_sample)
        .field("floating_point", info.floating_point)
        .field("channels", info.channels)
        .field("total_blocks", info.total_blocks)
        .field("length_ms", info.length_ms)
        .field("average_bitrate_kbps", info.average_bitrate)
        .field("original_bytes", info.wav_total_bytes)
        .field("ape_bytes", info.ape_total_bytes)
        .field("compression_ratio", ratio)
        .field("quick_verify_supported", info.quick_verify_supported)
        .end_object();
}

void print_info_text(const fs::path& file, const ape::FileInfo& info)
{
    const double ratio = info.wav_total_bytes > 0
        ? 100.0 * static_cast<double>(info.ape_total_bytes) / static_cast<double>(info.wav_total_bytes)
        : 0.0;
    std::println("檔案          {}", ape::path_to_utf8(file));
    std::println("格式版本      {}", version_text(info.file_version));
    std::println("編碼程式版本  {}", version_text(info.program_version));
    std::println("壓縮等級      {}（{}）", ape::compression_level_name(info.compression_level), info.compression_level);
    std::println("原始容器      {}", info.container);
    std::println("取樣率        {} Hz", info.sample_rate);
    std::println("位元深度      {} bit{}", info.bits_per_sample, info.floating_point ? "（浮點）" : "");
    std::println("聲道數        {}", info.channels);
    std::println("長度          {:.3f} 秒", static_cast<double>(info.length_ms) / 1000.0);
    std::println("位元率        {} kbps", info.average_bitrate);
    std::println("原始大小      {} 位元組", info.wav_total_bytes);
    std::println("壓縮後大小    {} 位元組", info.ape_total_bytes);
    std::println("壓縮比例      {:.2f}%", ratio);
}

void begin_report(ape::JsonWriter& json, std::string_view command)
{
    json.begin_object()
        .field("tool", "ape-studio-cli")
        .field("version", APE_STUDIO_VERSION)
        .field("sdk_version", ape::sdk_version())
        .field("command", command);
}

void emit(const ape::JsonWriter& json)
{
    std::fwrite(json.str().data(), 1, json.str().size(), stdout);
    std::fputc('\n', stdout);
}

std::string_view status_text(ape::Status status)
{
    switch (status) {
    case ape::Status::ok: return "完成";
    case ape::Status::skipped: return "略過";
    case ape::Status::failed: return "失敗";
    case ape::Status::invalid: return "驗證未通過";
    case ape::Status::cancelled: return "已取消";
    }
    return "";
}

int exit_code_for(const std::vector<Task>& tasks)
{
    bool failed = false;
    bool invalid = false;
    for (const Task& task : tasks) {
        if (task.result.status == ape::Status::cancelled)
            return kExitCancelled;
        failed |= task.result.status == ape::Status::failed;
        invalid |= task.result.status == ape::Status::invalid;
    }
    if (failed)
        return kExitFailure;
    return invalid ? kExitInvalid : kExitOk;
}

// ---------------------------------------------------------------------------
// 子命令

int run_info(const Options& options)
{
    std::vector<Task> tasks = expand_inputs(options, Command::info);
    ape::JsonWriter json;
    if (options.json) {
        begin_report(json, "info");
        json.key("results").begin_array();
    }

    bool first = true;
    for (Task& task : tasks) {
        std::optional<ape::FileInfo> info;
        if (task.setup_error) {
            task.result = {ape::Status::failed, {}, task.setup_error, {}};
        } else if (const auto read = ape::read_info(task.input); read) {
            info = *read;
        } else {
            task.result = {ape::Status::failed, {}, read.error(), {}};
        }

        if (options.json) {
            json.begin_object()
                .field("input", ape::path_to_utf8(task.input))
                .field("status", ape::status_name(task.result.status));
            write_error(json, task.result.error);
            if (info)
                write_info_json(json, *info);
            json.end_object();
        } else if (info) {
            if (!first)
                std::println();
            print_info_text(task.input, *info);
        } else {
            std::println(stderr, "錯誤：無法讀取 {}：{}（代碼 {}）", ape::path_to_utf8(task.input),
                         task.result.error->message, task.result.error->code);
        }
        first = false;
    }

    const int exit_code = tasks.empty() ? kExitFailure : exit_code_for(tasks);
    if (options.json) {
        json.end_array().field("exit_code", exit_code).end_object();
        emit(json);
    } else if (tasks.empty()) {
        std::println(stderr, "錯誤：找不到可處理的 APE 檔");
    }
    return exit_code;
}

int run_jobs(const CommandSpec& spec, const Options& options)
{
    std::vector<Task> tasks = expand_inputs(options, spec.command);
    if (tasks.empty()) {
        std::println(stderr, "錯誤：找不到可處理的檔案");
        return kExitFailure;
    }
    if (spec.has_output)
        assign_outputs(tasks, options, spec.command);

    const int jobs = ape::plan_parallel_jobs(options.jobs, options.threads, ape::logical_processor_count());
    const bool show_progress = !options.json && tasks.size() == 1 && _isatty(_fileno(stderr));
    std::mutex print_mutex;
    std::size_t done = 0;

    auto work = [&](std::size_t index) {
        Task& task = tasks[index];
        task.started = true;
        const auto start = std::chrono::steady_clock::now();

        if (task.setup_error) {
            task.result = {ape::Status::failed, task.output, task.setup_error, {}};
        } else {
            int last_percent = -1;
            ape::RunOptions run{options.threads, g_stop.get_token(), {}};
            if (show_progress) {
                run.progress = [&](double fraction) {
                    const int percent = static_cast<int>(fraction * 100.0);
                    if (percent != last_percent) {
                        last_percent = percent;
                        std::print(stderr, "\r{:3}%", percent);
                    }
                };
            }
            switch (spec.command) {
            case Command::encode:
                task.result = ape::encode_file(task.input, task.output, options.level, options.policy, run);
                break;
            case Command::decode:
                task.result = ape::decode_file(task.input, task.output, options.policy, run);
                break;
            case Command::convert:
                task.result = ape::convert_file(task.input, task.output, options.level, options.policy, run);
                break;
            case Command::verify:
                task.result = ape::verify_file(task.input, options.mode, run);
                break;
            case Command::info:
                break;
            }
            if (show_progress)
                std::print(stderr, "\r    \r");
        }
        task.elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                              std::chrono::steady_clock::now() - start).count();

        if (options.json)
            return;
        std::lock_guard lock(print_mutex);
        ++done;
        const auto& r = task.result;
        std::string line = std::format("[{}/{}] {}  {}", done, tasks.size(), status_text(r.status),
                                       ape::path_to_utf8(task.input));
        if (spec.has_output && r.status == ape::Status::ok)
            line += std::format(" -> {}", ape::path_to_utf8(r.output));
        if (spec.command == Command::verify && r.status == ape::Status::ok)
            line += r.verify_mode_used == ape::VerifyMode::quick ? "（快速驗證）" : "（完整驗證）";
        if (r.error && r.status != ape::Status::ok)
            line += std::format("：{}（代碼 {}）", r.error->message, r.error->code);
        std::println(r.status == ape::Status::failed || r.status == ape::Status::invalid ? stderr : stdout, "{}", line);
    };

    ape::run_batch(tasks.size(), jobs, g_stop.get_token(), work);

    // 取消後尚未開始的工作標記為已取消
    for (Task& task : tasks) {
        if (!task.started) {
            task.result.status = ape::Status::cancelled;
            task.result.error = ape::make_error(ape::errc::cancelled);
        }
    }

    std::map<ape::Status, int> counts;
    for (const Task& task : tasks)
        ++counts[task.result.status];
    const int exit_code = exit_code_for(tasks);

    if (options.json) {
        ape::JsonWriter json;
        begin_report(json, spec.name);
        json.field("jobs", jobs).field("threads_per_job", options.threads);
        if (spec.has_level)
            json.field("level", ape::compression_level_name(std::to_underlying(options.level)));
        json.key("results").begin_array();
        for (const Task& task : tasks) {
            json.begin_object().field("input", ape::path_to_utf8(task.input));
            if (spec.has_output) {
                json.key("output");
                if (task.result.output.empty())
                    json.null();
                else
                    json.value(ape::path_to_utf8(task.result.output));
            }
            json.field("status", ape::status_name(task.result.status));
            if (spec.command == Command::verify)
                json.field("mode", task.result.verify_mode_used == ape::VerifyMode::quick ? "quick" : "full");
            write_error(json, task.result.error);
            json.field("elapsed_ms", task.elapsed_ms).end_object();
        }
        json.end_array();
        json.key("summary").begin_object().field("total", static_cast<std::int64_t>(tasks.size()));
        for (const auto status : {ape::Status::ok, ape::Status::skipped, ape::Status::failed, ape::Status::invalid,
                                  ape::Status::cancelled})
            json.field(ape::status_name(status), counts[status]);
        json.end_object().field("exit_code", exit_code).end_object();
        emit(json);
    } else {
        std::println("合計 {} 個：完成 {}、略過 {}、失敗 {}、驗證未通過 {}、已取消 {}", tasks.size(),
                     counts[ape::Status::ok], counts[ape::Status::skipped], counts[ape::Status::failed],
                     counts[ape::Status::invalid], counts[ape::Status::cancelled]);
    }
    return exit_code;
}

int run_version(std::span<wchar_t*> args)
{
    const bool json = args.size() == 1 && std::wstring_view(args[0]) == L"--json";
    if (!args.empty() && !json) {
        std::println(stderr, "錯誤：version 只接受 --json");
        return kExitUsage;
    }
    if (json) {
        ape::JsonWriter writer;
        writer.begin_object()
            .field("tool", "ape-studio-cli")
            .field("version", APE_STUDIO_VERSION)
            .field("sdk_version", ape::sdk_version())
            .end_object();
        emit(writer);
    } else {
        std::println("ape-studio-cli {}（Monkey's Audio SDK {}）", APE_STUDIO_VERSION, ape::sdk_version());
    }
    return kExitOk;
}

} // namespace

int wmain(int argc, wchar_t* argv[])
{
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCtrlHandler(on_console_ctrl, TRUE);

    std::span<wchar_t*> args(argv, static_cast<std::size_t>(argc));
    if (args.size() < 2) {
        print_help();
        return kExitUsage;
    }
    const std::string command = ape::to_utf8(args[1]);
    const auto rest = args.subspan(2);

    if (command == "help" || command == "--help" || command == "-h") {
        print_help(rest.empty() ? std::string() : ape::to_utf8(rest[0]));
        return kExitOk;
    }
    if (command == "version" || command == "--version")
        return run_version(rest);

    const CommandSpec* spec = find_command(command);
    if (!spec) {
        std::println(stderr, "錯誤：未知的子命令 {}（執行 ape-studio-cli help 查看說明）", command);
        return kExitUsage;
    }
    const auto options = parse_options(*spec, rest);
    if (!options) {
        std::println(stderr, "錯誤：{}（執行 ape-studio-cli help {} 查看說明）", options.error().message, spec->name);
        return kExitUsage;
    }
    return spec->command == Command::info ? run_info(*options) : run_jobs(*spec, *options);
}
