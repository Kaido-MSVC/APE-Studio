// ape-studio-cli：APE Studio 命令列工具。所有編解碼與標籤工作都透過 ape-core 處理。
// 文字以英文原文撰寫，經 ape::tr／ape::trf 依目前語言翻譯（與 GUI 共用 lang/*.po）。

#include "ape/batch.h"
#include "ape/core.h"
#include "ape/i18n.h"
#include "ape/json.h"
#include "ape/tag.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <expected>
#include <filesystem>
#include <format>
#include <map>
#include <memory>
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
using ape::tr;
using ape::trf;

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

// 輸出一行翻譯後的文字
template <typename... Args>
void say(std::FILE* stream, std::string_view msgid, const Args&... args)
{
    std::println(stream, "{}", trf(msgid, args...));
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
    ape::TagImport tag_import = ape::TagImport::convert;
};

struct UsageError {
    std::string message;
};

void print_help(std::string_view topic = {})
{
    say(stdout, "APE Studio CLI {0} (Monkey's Audio SDK {1})", APE_STUDIO_VERSION, ape::sdk_version());
    std::println();
    if (topic.empty()) {
        say(stdout, "Usage: ape-studio-cli <command> [options] <inputs...>");
        std::println();
        say(stdout, "Commands:");
        say(stdout, "  encode   Convert uncompressed audio (WAV, AIFF, W64, SND, CAF) to APE");
        say(stdout, "  decode   Restore APE to its original container or decode an APL track");
        say(stdout, "  convert  Recompress APE or export an APL track to APE (keeps tags)");
        say(stdout, "  verify   Verify the integrity of APE files");
        say(stdout, "  info     Show APE file information");
        say(stdout, "  tag      Read, edit and remove APEv2 tags, cover art and cue sheets");
        say(stdout, "  help     Show help (help <command> shows the options of that command)");
        say(stdout, "  version  Show the version");
        std::println();
        say(stdout, "Inputs can be files or folders; folders only include files with matching extensions, add -r to include subfolders.");
        say(stdout, "Exit codes: 0 success, 1 some items failed, 2 invalid arguments, 3 verification failed, 130 cancelled.");
        say(stdout, "Global option: --lang <language>  en, zh-TW, ja or system (default: follow the system)");
        return;
    }

    if (topic == "tag") {
        say(stdout, "Usage: ape-studio-cli tag <action> [options] <APE or APL files...>");
        std::println();
        say(stdout, "Actions:");
        say(stdout, "  show           Show tags");
        say(stdout, "  set            Add, change or remove fields (written in one step)");
        say(stdout, "  clear          Remove all APE tag fields");
        say(stdout, "  export-cover   Export the cover image (one file only)");
        say(stdout, "  export-cue     Export the Cuesheet field as .cue (UTF-8 with BOM, one file only)");
        std::println();
        say(stdout, "Options of set (can be repeated):");
        say(stdout, "  --field <name>=<value>        Set a text field; repeat a name for a multi-value field");
        say(stdout, "  --remove <name>               Remove a field");
        say(stdout, "  --cover <image>               Set Cover Art (front) (standard SDK field)");
        say(stdout, "  --cover-back <image>          Set Cover Art (back) (common convention)");
        say(stdout, "  --cover-field <name>=<image>  Set a cover under another name");
        say(stdout, "  --cuesheet <file.cue>         Import a .cue file into the Cuesheet field");
        say(stdout, "  --cue-encoding <encoding>     auto (default), utf8, ansi, cp<code page> (for example cp932)");
        std::println();
        say(stdout, "Options of set and clear:");
        say(stdout, "  --keep-id3v1                  Keep the ID3v1 tag (removed by default, with a notice)");
        std::println();
        say(stdout, "Options of export-cover and export-cue:");
        say(stdout, "  -o, --output <path>           Output file (default: next to the APE file)");
        say(stdout, "  --overwrite <policy>          fail (default), overwrite, skip, rename");
        say(stdout, "  --field <name>                Field to export with export-cover (default Cover Art (front))");
        std::println();
        say(stdout, "Common options: -r (include subfolders), --json");
        return;
    }

    const CommandSpec* spec = find_command(topic);
    if (!spec) {
        say(stdout, "Unknown command: {}", topic);
        return;
    }
    say(stdout, "Usage: ape-studio-cli {} [options] <inputs...>", spec->name);
    std::println();
    say(stdout, "Options:");
    if (spec->has_output) {
        say(stdout, "  -o, --output <path>     Output file (single input file) or output folder.");
        if (spec->command == Command::convert)
            say(stdout, "                          Required for convert.");
        else
            say(stdout, "                          Default: next to the input file.");
        say(stdout, "  --overwrite <policy>    fail (default), overwrite, skip, rename");
    }
    if (spec->has_level)
        say(stdout, "  -l, --level <level>     fast, normal (default), high, extra-high, insane");
    if (spec->command == Command::encode) {
        say(stdout, "  --no-import-tags        Do not convert ID3v2 / LIST INFO metadata in the source into APEv2 tags");
        say(stdout, "                          (the original chunks are kept in the APE file either way)");
    }
    if (spec->has_mode)
        say(stdout, "  --mode <mode>           full (default, full decode), quick (MD5; old files fall back to full)");
    if (spec->command != Command::info) {
        say(stdout, "  -j, --jobs <count>      Number of files processed at the same time (default: automatic)");
        say(stdout, "  -t, --threads <count>   SDK threads per file (default 1, up to 32)");
        say(stdout, "                          Threads and jobs are limited to fit the logical processor count");
    }
    say(stdout, "  -r, --recursive         Include subfolders of input folders");
    say(stdout, "  --json                  Print the result as JSON (UTF-8, to standard output)");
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
                return std::unexpected(UsageError{trf("Option {} needs a value", name)});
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
                return std::unexpected(
                    UsageError{trf("{0} must be an integer from {1} to {2}: {3}", name, minimum, maximum, *text)});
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
                return std::unexpected(UsageError{trf("Unknown overwrite policy: {}", *value)});
            options.policy = *policy;
        } else if (spec.has_level && (name == "-l" || name == "--level")) {
            auto value = take_text();
            if (!value)
                return std::unexpected(value.error());
            const auto level = ape::parse_compression_level(*value);
            if (!level)
                return std::unexpected(UsageError{trf("Unknown compression level: {}", *value)});
            options.level = *level;
        } else if (spec.command == Command::encode && name == "--no-import-tags") {
            options.tag_import = ape::TagImport::skip;
        } else if (spec.has_mode && name == "--mode") {
            auto value = take_text();
            if (!value)
                return std::unexpected(value.error());
            const auto mode = ape::parse_verify_mode(*value);
            if (!mode)
                return std::unexpected(UsageError{trf("Unknown verify mode: {}", *value)});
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
            return std::unexpected(UsageError{trf("{0} does not support option {1}", spec.name, name)});
        }
    }

    if (options.inputs.empty())
        return std::unexpected(UsageError{std::string(tr("No input files were specified"))});
    if (spec.command == Command::convert && !options.output)
        return std::unexpected(
            UsageError{std::string(tr("convert needs -o with an output file or folder, so the source is never overwritten"))});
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

std::vector<Task> expand_inputs(const Options& options, Command command, bool allow_apl = true)
{
    auto matches = [&](const fs::path& path) {
        if (command == Command::encode)
            return has_extension(path, kAudioExtensions);
        const auto kind = ape::sdk_file_kind(path);
        return kind == ape::SdkFileKind::ape || (allow_apl && kind == ape::SdkFileKind::apl);
    };
    std::vector<Task> tasks;
    std::set<std::wstring> seen;  // 重複項目只處理一次

    auto add = [&](const fs::path& file, fs::path relative, std::optional<ape::Error> error = {}) {
        std::error_code ec;
        const fs::path canonical = fs::weakly_canonical(file, ec);
        if (!seen.insert(lower((ec ? file : canonical).native())).second)
            return;
        Task task;
        task.input = file;
        task.relative = std::move(relative);
        task.setup_error = std::move(error);
        tasks.push_back(std::move(task));
    };

    for (const fs::path& input : options.inputs) {
        std::error_code ec;
        if (fs::is_directory(input, ec)) {
            std::vector<fs::path> files;
            auto collect = [&](auto iterator) {
                for (; !ec && iterator != decltype(iterator){}; iterator.increment(ec)) {
                    std::error_code entry_error;
                    if (iterator->is_regular_file(entry_error) && matches(iterator->path()))
                        files.push_back(iterator->path());
                    else if (entry_error)
                        add(iterator->path(), iterator->path().lexically_relative(input),
                            ape::make_error(ape::errc::input_not_found, ape::path_to_utf8(iterator->path())));
                }
            };
            if (options.recursive)
                collect(fs::recursive_directory_iterator(input, fs::directory_options::skip_permission_denied, ec));
            else
                collect(fs::directory_iterator(input, fs::directory_options::skip_permission_denied, ec));
            std::ranges::sort(files);
            for (const auto& file : files)
                add(file, file.lexically_relative(input));
            if (ec)
                add(input, input.filename(), ape::make_error(ape::errc::input_not_found, ape::path_to_utf8(input)));
        } else {
            add(input, input.filename(), fs::exists(input, ec) ? std::nullopt :
                std::optional{ape::make_error(ape::errc::input_not_found, ape::path_to_utf8(input))});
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
        return std::string(tr("Unknown"));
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
        .field("format_version", std::format("{}.{:02}", info.file_version / 1000, (info.file_version % 1000) / 10))
        .field("format_version_raw", info.file_version)
        .field("program_version",
               info.program_version > 0
                   ? std::format("{}.{:02}", info.program_version / 1000, (info.program_version % 1000) / 10)
                   : std::string())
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
    say(stdout, "File:               {}", ape::path_to_utf8(file));
    say(stdout, "Format version:     {}", version_text(info.file_version));
    say(stdout, "Encoder version:    {}", version_text(info.program_version));
    say(stdout, "Compression level:  {0} ({1})", ape::compression_level_name(info.compression_level), info.compression_level);
    say(stdout, "Original container: {}", info.container);
    say(stdout, "Sample rate:        {} Hz", info.sample_rate);
    if (info.floating_point)
        say(stdout, "Bit depth:          {} bit (floating point)", info.bits_per_sample);
    else
        say(stdout, "Bit depth:          {} bit", info.bits_per_sample);
    say(stdout, "Channels:           {}", info.channels);
    say(stdout, "Length:             {:.3f} s", static_cast<double>(info.length_ms) / 1000.0);
    say(stdout, "Bitrate:            {} kbps", info.average_bitrate);
    say(stdout, "Original size:      {} bytes", info.wav_total_bytes);
    say(stdout, "Compressed size:    {} bytes", info.ape_total_bytes);
    say(stdout, "Compression ratio:  {:.2f}%", ratio);
}

void begin_report(ape::JsonWriter& json, std::string_view command)
{
    json.begin_object()
        .field("tool", "ape-studio-cli")
        .field("version", APE_STUDIO_VERSION)
        .field("sdk_version", ape::sdk_version())
        .field("language", ape::current_language())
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
    case ape::Status::ok: return tr("Done");
    case ape::Status::skipped: return tr("Skipped");
    case ape::Status::failed: return tr("Failed");
    case ape::Status::invalid: return tr("Verification failed");
    case ape::Status::cancelled: return tr("Cancelled");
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

std::string tag_kinds_text(const ape::TagInfo& tag)
{
    std::string kinds;
    if (tag.has_ape_tag)
        kinds = "APEv2";
    if (tag.has_id3v1)
        kinds = kinds.empty() ? std::string("ID3v1") : trf("{0}, {1}", kinds, "ID3v1");
    return kinds.empty() ? std::string(tr("None")) : kinds;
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

        // 規格 5.6：資訊中包含標籤摘要（詳細內容用 tag show）
        std::optional<ape::TagInfo> tag;
        if (info) {
            if (auto read = ape::read_tags(task.input))
                tag = std::move(*read);
        }

        if (options.json) {
            json.begin_object()
                .field("input", ape::path_to_utf8(task.input))
                .field("status", ape::status_name(task.result.status));
            write_error(json, task.result.error);
            if (info)
                write_info_json(json, *info);
            if (tag) {
                json.key("tag_summary").begin_object()
                    .field("has_ape_tag", tag->has_ape_tag)
                    .field("has_id3v1", tag->has_id3v1)
                    .field("field_count", static_cast<std::int64_t>(tag->fields.size()))
                    .field("corrupt", tag->corrupt)
                    .end_object();
            }
            json.end_object();
        } else if (info) {
            if (!first)
                std::println();
            print_info_text(task.input, *info);
            if (tag) {
                if (tag->corrupt)
                    say(stdout, "Tags:               {0} ({1} fields, damaged)", tag_kinds_text(*tag), tag->fields.size());
                else
                    say(stdout, "Tags:               {0} ({1} fields)", tag_kinds_text(*tag), tag->fields.size());
            }
        } else {
            say(stderr, "Error: cannot read {0}: {1} (code {2})", ape::path_to_utf8(task.input),
                task.result.error->message, task.result.error->code);
        }
        first = false;
    }

    const int exit_code = tasks.empty() ? kExitFailure : exit_code_for(tasks);
    if (options.json) {
        json.end_array().field("exit_code", exit_code).end_object();
        emit(json);
    } else if (tasks.empty()) {
        say(stderr, "Error: no APE files to process were found");
    }
    return exit_code;
}

std::string_view tag_source_text(std::string_view source)
{
    if (source == "id3v2")
        return "ID3v2";
    if (source == "riff_info")
        return "LIST INFO";
    return source;
}

int run_jobs(const CommandSpec& spec, const Options& options)
{
    std::vector<Task> tasks = expand_inputs(options, spec.command);
    if (tasks.empty()) {
        say(stderr, "Error: no files to process were found");
        return kExitFailure;
    }
    if (spec.has_output)
        assign_outputs(tasks, options, spec.command);

    // 派工前收集整批來源檔的實際身分：輸出指到任何一個來源（含硬連結、短檔名等別名）時一律拒絕
    auto sources = std::make_shared<ape::SourceSet>();
    std::vector<fs::path> outputs(tasks.size());
    if (spec.has_output) {
        for (std::size_t i = 0; i < tasks.size(); ++i) {
            sources->add(tasks[i].input);
            if (!tasks[i].setup_error)
                outputs[i] = tasks[i].output;
        }
    }
    const ape::OutputPlan output_plan(outputs, sources.get());

    const int cpus = ape::logical_processor_count();
    const int threads = std::min(options.threads, cpus);
    const int jobs = ape::plan_parallel_jobs(options.jobs, threads, cpus);
    const bool show_progress = !options.json && tasks.size() == 1 && _isatty(_fileno(stderr));
    std::mutex print_mutex;
    std::size_t done = 0;

    auto work = [&](std::size_t index) {
        Task& task = tasks[index];
        task.started = true;
        const auto start = std::chrono::steady_clock::now();

        if (task.setup_error) {
            task.result = {ape::Status::failed, task.output, task.setup_error, {}};
        } else if (const auto& error = output_plan.error(index)) {
            task.result = {ape::Status::failed, task.output, error, {}};
        } else {
            int last_percent = -1;
            ape::RunOptions run{threads, g_stop.get_token(), {}, sources, &output_plan};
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
                task.result = ape::encode_file(task.input, task.output, options.level, options.policy, run, options.tag_import);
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
        std::string line = trf("[{0}/{1}] {2}  {3}", done, tasks.size(), status_text(r.status), ape::path_to_utf8(task.input));
        if (spec.has_output && r.status == ape::Status::ok)
            line += trf(" -> {}", ape::path_to_utf8(r.output));
        if (spec.command == Command::verify && r.status == ape::Status::ok)
            line += r.verify_mode_used == ape::VerifyMode::quick ? tr(" (quick verify)") : tr(" (full verify)");
        if (r.error && r.status != ape::Status::ok)
            line += trf(": {0} (code {1})", r.error->message, r.error->code);
        std::println(r.status == ape::Status::failed || r.status == ape::Status::invalid ? stderr : stdout, "{}", line);
        if (r.tag_import) {
            if (r.tag_import->field_count > 0)
                say(stdout, "      Tags: {0} fields converted from {1}", r.tag_import->field_count, tag_source_text(r.tag_import->source));
            else
                say(stdout, "      Tags: no metadata to convert");
            for (const auto& note : r.tag_import->notes)
                say(stdout, "      Note: {}", note);
        }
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
        json.field("jobs", jobs).field("threads_per_job", threads);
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
            if (spec.command == Command::encode) {
                json.key("tag_import");
                if (const auto& report = task.result.tag_import) {
                    json.begin_object().key("source");
                    if (report->source.empty())
                        json.null();
                    else
                        json.value(std::string_view(report->source));
                    json.field("field_count", report->field_count).key("notes").begin_array();
                    for (const auto& note : report->notes)
                        json.value(std::string_view(note));
                    json.end_array().end_object();
                } else {
                    json.null();
                }
            }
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
        say(stdout, "Total {0}: done {1}, skipped {2}, failed {3}, verification failed {4}, cancelled {5}", tasks.size(),
            counts[ape::Status::ok], counts[ape::Status::skipped], counts[ape::Status::failed],
            counts[ape::Status::invalid], counts[ape::Status::cancelled]);
    }
    return exit_code;
}

// ---------------------------------------------------------------------------
// tag 子命令

struct TagOptions {
    std::string action;
    std::vector<fs::path> inputs;
    ape::TagEdit edit;
    std::vector<std::pair<std::string, fs::path>> covers;  // 欄位名稱、圖片檔
    std::optional<fs::path> cuesheet;
    ape::CueEncoding cue_encoding;
    std::optional<fs::path> output;
    ape::OverwritePolicy policy = ape::OverwritePolicy::fail;
    std::string export_field = std::string(ape::kCoverFront);
    bool json = false;
    bool recursive = false;
};

bool iequals_ascii(std::string_view a, std::string_view b)
{
    return a.size() == b.size() && std::ranges::equal(a, b, [](char x, char y) {
        return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
    });
}

std::expected<TagOptions, UsageError> parse_tag_options(std::span<wchar_t*> args)
{
    if (args.empty())
        return std::unexpected(UsageError{std::string(tr("tag needs an action: show, set, clear, export-cover, export-cue"))});
    TagOptions options;
    options.action = ape::to_utf8(args[0]);
    const bool is_set = options.action == "set";
    const bool is_clear = options.action == "clear";
    const bool is_export = options.action == "export-cover" || options.action == "export-cue";
    if (!is_set && !is_clear && !is_export && options.action != "show")
        return std::unexpected(UsageError{trf("Unknown tag action: {}", options.action)});
    options.edit.clear = is_clear;

    for (std::size_t i = 1; i < args.size(); ++i) {
        const std::wstring_view raw(args[i]);
        if (raw.size() < 2 || raw[0] != L'-') {
            options.inputs.emplace_back(raw);
            continue;
        }
        const std::string name = ape::to_utf8(raw);
        auto value = [&]() -> std::expected<std::wstring, UsageError> {
            if (i + 1 >= args.size())
                return std::unexpected(UsageError{trf("Option {} needs a value", name)});
            return std::wstring(args[++i]);
        };
        // 「名稱=值」格式
        auto assignment = [&]() -> std::expected<std::pair<std::string, std::wstring>, UsageError> {
            auto text = value();
            if (!text)
                return std::unexpected(text.error());
            const auto eq = text->find(L'=');
            if (eq == std::wstring::npos || eq == 0)
                return std::unexpected(UsageError{trf("{} must be written as name=value", name)});
            return std::pair{ape::to_utf8(text->substr(0, eq)), text->substr(eq + 1)};
        };

        if (name == "--json") {
            options.json = true;
        } else if (name == "-r" || name == "--recursive") {
            options.recursive = true;
        } else if (is_set && name == "--field") {
            auto pair = assignment();
            if (!pair)
                return std::unexpected(pair.error());
            auto& list = options.edit.set_text;
            auto found = std::ranges::find_if(list, [&](const auto& t) { return iequals_ascii(t.name, pair->first); });
            if (found == list.end()) {
                list.push_back({pair->first, {}});
                found = std::prev(list.end());
            }
            if (!pair->second.empty())
                found->values.push_back(ape::to_utf8(pair->second));
        } else if (is_set && name == "--remove") {
            auto text = value();
            if (!text)
                return std::unexpected(text.error());
            options.edit.remove.push_back(ape::to_utf8(*text));
        } else if (is_set && (name == "--cover" || name == "--cover-back")) {
            auto text = value();
            if (!text)
                return std::unexpected(text.error());
            options.covers.emplace_back(name == "--cover" ? ape::kCoverFront : ape::kCoverBack, fs::path(*text));
        } else if (is_set && name == "--cover-field") {
            auto pair = assignment();
            if (!pair)
                return std::unexpected(pair.error());
            options.covers.emplace_back(pair->first, fs::path(pair->second));
        } else if (is_set && name == "--cuesheet") {
            auto text = value();
            if (!text)
                return std::unexpected(text.error());
            options.cuesheet = fs::path(*text);
        } else if (is_set && name == "--cue-encoding") {
            auto text = value();
            if (!text)
                return std::unexpected(text.error());
            const auto encoding = ape::parse_cue_encoding(ape::to_utf8(*text));
            if (!encoding)
                return std::unexpected(UsageError{trf("Unknown CUE encoding: {}", ape::to_utf8(*text))});
            options.cue_encoding = *encoding;
        } else if ((is_set || is_clear) && name == "--keep-id3v1") {
            options.edit.keep_id3v1 = true;
        } else if (is_export && (name == "-o" || name == "--output")) {
            auto text = value();
            if (!text)
                return std::unexpected(text.error());
            options.output = fs::path(*text);
        } else if (is_export && name == "--overwrite") {
            auto text = value();
            if (!text)
                return std::unexpected(text.error());
            const auto policy = ape::parse_overwrite_policy(ape::to_utf8(*text));
            if (!policy)
                return std::unexpected(UsageError{trf("Unknown overwrite policy: {}", ape::to_utf8(*text))});
            options.policy = *policy;
        } else if (options.action == "export-cover" && name == "--field") {
            auto text = value();
            if (!text)
                return std::unexpected(text.error());
            options.export_field = ape::to_utf8(*text);
        } else {
            return std::unexpected(UsageError{trf("tag {0} does not support option {1}", options.action, name)});
        }
    }

    if (options.inputs.empty())
        return std::unexpected(UsageError{std::string(tr("No input files were specified"))});
    if (is_export && options.inputs.size() != 1)
        return std::unexpected(UsageError{trf("tag {} accepts only one input file", options.action)});
    if (is_set && options.edit.set_text.empty() && options.edit.remove.empty() && options.covers.empty() &&
        !options.cuesheet)
        return std::unexpected(UsageError{std::string(tr("tag set needs at least one of --field, --remove, --cover or --cuesheet"))});
    for (const auto& name : options.edit.remove) {
        if (auto error = ape::validate_field_name(name))
            return std::unexpected(UsageError{error->message});
    }
    return options;
}

std::string tag_version_text(int version)
{
    return std::format("{}.{}", version / 1000, (version % 1000) / 100);
}

void write_tag_json(ape::JsonWriter& json, const ape::TagInfo& tag)
{
    json.key("tag").begin_object()
        .field("has_ape_tag", tag.has_ape_tag)
        .field("ape_tag_version", tag.has_ape_tag ? tag_version_text(tag.ape_tag_version) : std::string())
        .field("has_id3v1", tag.has_id3v1)
        .field("tag_bytes", tag.tag_bytes)
        .field("corrupt", tag.corrupt);
    json.key("fields").begin_array();
    for (const auto& field : tag.fields) {
        json.begin_object()
            .field("name", std::string_view(field.name))
            .field("type", ape::field_type_name(field.type))
            .field("read_only", field.read_only)
            .field("source", std::string_view(field.source));
        if (field.type == ape::FieldType::text || field.type == ape::FieldType::external) {
            json.key("values").begin_array();
            for (const auto& v : field.values)
                json.value(std::string_view(v));
            json.end_array();
        } else {
            json.field("size", static_cast<std::int64_t>(field.data.size()));
            if (const auto cover = ape::parse_cover_value(field.data); cover && field.name.starts_with("Cover Art"))
                json.field("image_extension", std::string_view(cover->extension));
        }
        json.end_object();
    }
    json.end_array().end_object();
}

void print_tag_text(const fs::path& file, const ape::TagInfo& tag)
{
    say(stdout, "File:  {}", ape::path_to_utf8(file));
    std::string kinds = tag.has_ape_tag ? std::format("APEv{}", tag_version_text(tag.ape_tag_version)) : "";
    if (tag.has_id3v1)
        kinds = kinds.empty() ? std::string("ID3v1") : trf("{0}, {1}", kinds, "ID3v1");
    say(stdout, "Tags:  {0} ({1} bytes)", kinds.empty() ? std::string(tr("None")) : kinds, tag.tag_bytes);
    if (tag.corrupt)
        say(stdout, "       Warning: the tag is damaged; only some fields may have been read");
    if (!tag.has_ape_tag && tag.has_id3v1 && !tag.fields.empty())
        say(stdout, "       These fields come from ID3v1 and will be converted to APEv2 when written");
    for (const auto& field : tag.fields) {
        std::string text;
        if (field.type == ape::FieldType::text || field.type == ape::FieldType::external) {
            bool multiline = false;
            for (std::size_t i = 0; i < field.values.size(); ++i) {
                multiline |= field.values[i].find('\n') != std::string::npos;
                text += (i ? "; " : "") + field.values[i];
            }
            if (multiline)
                text = trf("(multi-line text, {} bytes)", text.size());
        } else if (const auto cover = ape::parse_cover_value(field.data); cover && field.name.starts_with("Cover Art")) {
            text = trf("(binary, {0} bytes, {1} image)", field.data.size(), cover->extension);
        } else {
            text = trf("(binary, {} bytes)", field.data.size());
        }
        if (field.read_only)
            say(stdout, "  {0} (read-only): {1}", field.name, text);
        else
            say(stdout, "  {0}: {1}", field.name, text);
    }
}

// 匯出檔的預設名稱：<APE 檔名>.cover-front.jpg、<APE 檔名>.cue
fs::path export_path(const TagOptions& options, const fs::path& input, std::wstring suffix)
{
    fs::path name = input.stem();
    name += suffix;
    if (!options.output)
        return input.parent_path() / name;
    if (looks_like_directory(*options.output))
        return *options.output / name;
    return *options.output;
}

int run_tag(std::span<wchar_t*> args)
{
    auto parsed = parse_tag_options(args);
    if (!parsed) {
        say(stderr, "Error: {} (run ape-studio-cli help tag for help)", parsed.error().message);
        return kExitUsage;
    }
    TagOptions& options = *parsed;

    // 封面與 CUE 只讀一次，套用到每個檔案
    for (const auto& [field, image] : options.covers) {
        const auto value = ape::make_cover_value(image);
        if (!value) {
            say(stderr, "Error: cannot read the cover {0}: {1}", ape::path_to_utf8(image), value.error().message);
            return kExitFailure;
        }
        options.edit.set_binary.push_back({field, *value});
    }
    std::string cue_encoding_used;
    if (options.cuesheet) {
        const auto cue = ape::read_cue_file(*options.cuesheet, options.cue_encoding);
        if (!cue) {
            say(stderr, "Error: cannot read {0}: {1}", ape::path_to_utf8(*options.cuesheet), cue.error().message);
            return kExitFailure;
        }
        cue_encoding_used = cue->encoding;
        options.edit.set_text.push_back({std::string(ape::kCuesheetField), {cue->utf8}});
    }

    Options expand;
    expand.inputs = options.inputs;
    expand.recursive = options.recursive;
    const bool modifies_tag = options.action == "set" || options.action == "clear";
    std::vector<Task> tasks = expand_inputs(expand, Command::info, !modifies_tag);
    if (tasks.empty()) {
        say(stderr, "Error: no APE files to process were found");
        return kExitFailure;
    }

    const bool export_cover = options.action == "export-cover";
    const bool exporting = export_cover || options.action == "export-cue";
    const std::string_view wanted = export_cover ? std::string_view(options.export_field) : ape::kCuesheetField;
    const std::wstring cover_suffix = iequals_ascii(wanted, ape::kCoverFront) ? L".cover-front"
                                    : iequals_ascii(wanted, ape::kCoverBack) ? L".cover-back" : L".cover";
    auto find_field = [&](const ape::TagInfo& tag) {
        return std::ranges::find_if(tag.fields, [&](const ape::TagField& f) { return iequals_ascii(f.name, wanted); });
    };
    ape::SourceSet export_sources;
    std::vector<fs::path> export_outputs(tasks.size());
    if (exporting) {
        for (std::size_t i = 0; i < tasks.size() && !g_stop.stop_requested(); ++i) {
            auto& task = tasks[i];
            export_sources.add(task.input);
            if (task.setup_error)
                continue;
            if (!export_cover) {
                export_outputs[i] = export_path(options, task.input, L".cue");
                continue;
            }
            const auto tag = ape::read_tags(task.input);
            if (!tag) {
                task.setup_error = tag.error();
                continue;
            }
            const auto field = find_field(*tag);
            if (field == tag->fields.end()) {
                task.setup_error = ape::make_error(ape::errc::field_not_found, std::string(wanted));
                continue;
            }
            const auto image = ape::parse_cover_value(field->data);
            if (!image) {
                task.setup_error = image.error();
                continue;
            }
            export_outputs[i] = export_path(options, task.input, cover_suffix + ape::from_utf8(image->extension));
        }
    }
    const ape::OutputPlan export_plan(export_outputs, &export_sources);

    ape::JsonWriter json;
    if (options.json) {
        begin_report(json, "tag");
        json.field("action", std::string_view(options.action));
        if (!cue_encoding_used.empty())
            json.field("cue_encoding", std::string_view(cue_encoding_used));
        json.key("results").begin_array();
    } else if (!cue_encoding_used.empty()) {
        say(stdout, "Cuesheet read as {}", cue_encoding_used);
    }

    std::size_t index = 0;
    for (Task& task : tasks) {
        ++index;
        std::optional<ape::TagInfo> shown;
        std::optional<ape::TagWriteResult> written;
        auto fail = [&](ape::Error error) { task.result = {ape::Status::failed, {}, std::move(error), {}}; };
        // Ctrl+C：已處理的檔案保留結果，尚未開始的檔案不再修改（docs/cli.md：結束代碼 130）
        if (g_stop.stop_requested()) {
            task.result = {ape::Status::cancelled, {}, ape::make_error(ape::errc::cancelled), {}};
        } else if (task.setup_error) {
            fail(*task.setup_error);
        } else if (const auto& error = export_plan.error(index - 1)) {
            fail(*error);
        } else if (options.action == "show") {
            if (auto tag = ape::read_tags(task.input))
                shown = std::move(*tag);
            else
                fail(tag.error());
        } else if (options.action == "set" || options.action == "clear") {
            if (auto result = ape::write_tags(task.input, options.edit))
                written = *result;
            else
                fail(result.error());
        } else {
            // export-cover／export-cue
            const auto tag = ape::read_tags(task.input);
            const auto& output = export_outputs[index - 1];
            if (!tag) {
                fail(tag.error());
            } else {
                const auto field = find_field(*tag);
                if (field == tag->fields.end()) {
                    fail(ape::make_error(ape::errc::field_not_found, std::string(wanted)));
                } else if (export_cover) {
                    if (const auto image = ape::parse_cover_value(field->data); !image) {
                        fail(image.error());
                    } else if (export_path(options, task.input, cover_suffix + ape::from_utf8(image->extension)) != output) {
                        fail(ape::make_error(ape::errc::commit_output, ape::path_to_utf8(output)));
                    } else {
                        task.result = ape::write_file(output, image->data, options.policy, &export_sources, &export_plan);
                    }
                } else {
                    std::string text;
                    for (std::size_t i = 0; i < field->values.size(); ++i)
                        text += (i ? "\r\n" : "") + field->values[i];
                    std::vector<unsigned char> bytes{0xEF, 0xBB, 0xBF};  // UTF-8 BOM（規格 5.5.4）
                    bytes.insert(bytes.end(), text.begin(), text.end());
                    task.result = ape::write_file(output, bytes, options.policy, &export_sources, &export_plan);
                }
            }
        }

        const auto& r = task.result;
        if (options.json) {
            json.begin_object()
                .field("input", ape::path_to_utf8(task.input))
                .field("status", ape::status_name(r.status));
            write_error(json, r.error);
            if (shown)
                write_tag_json(json, *shown);
            if (written) {
                json.field("field_count", written->field_count)
                    .field("id3v1_present", written->id3v1_present)
                    .field("id3v1_removed", written->id3v1_removed);
            }
            if (!r.output.empty())
                json.field("output", ape::path_to_utf8(r.output));
            json.end_object();
            continue;
        }

        if (r.status == ape::Status::failed) {
            say(stderr, "[{0}/{1}] Failed  {2}: {3} (code {4})", index, tasks.size(), ape::path_to_utf8(task.input),
                r.error->message, r.error->code);
        } else if (r.status == ape::Status::cancelled) {
            std::println("{}", trf("[{0}/{1}] {2}  {3}", index, tasks.size(), status_text(r.status), ape::path_to_utf8(task.input)));
        } else if (shown) {
            if (index > 1)
                std::println();
            print_tag_text(task.input, *shown);
        } else if (written) {
            say(stdout, "[{0}/{1}] Done  {2} ({3} fields)", index, tasks.size(), ape::path_to_utf8(task.input),
                written->field_count);
            if (written->id3v1_removed)
                say(stdout, "      Note: the ID3v1 tag was removed (its fields were merged into APEv2); add --keep-id3v1 to keep it");
        } else {
            std::println("{}", trf("[{0}/{1}] {2}  {3} -> {4}", index, tasks.size(), status_text(r.status),
                                   ape::path_to_utf8(task.input), ape::path_to_utf8(r.output)));
        }
    }

    const int exit_code = exit_code_for(tasks);
    if (options.json) {
        json.end_array().field("exit_code", exit_code).end_object();
        emit(json);
    }
    return exit_code;
}

int run_version(std::span<wchar_t*> args)
{
    const bool json = args.size() == 1 && std::wstring_view(args[0]) == L"--json";
    if (!args.empty() && !json) {
        say(stderr, "Error: version only accepts --json");
        return kExitUsage;
    }
    if (json) {
        ape::JsonWriter writer;
        writer.begin_object()
            .field("tool", "ape-studio-cli")
            .field("version", APE_STUDIO_VERSION)
            .field("sdk_version", ape::sdk_version())
            .field("language", ape::current_language())
            .end_object();
        emit(writer);
    } else {
        say(stdout, "ape-studio-cli {0} (Monkey's Audio SDK {1})", APE_STUDIO_VERSION, ape::sdk_version());
    }
    return kExitOk;
}

// 取出全域選項 --lang <語言> 或 --lang=<語言>（可放在任何位置）；回傳 false 表示值不正確
bool extract_language(std::vector<wchar_t*>& args, std::string& language, std::string& bad_value)
{
    for (std::size_t i = 1; i < args.size(); ++i) {
        const std::wstring_view arg(args[i]);
        std::optional<std::wstring_view> value;
        std::size_t remove = 0;
        if (arg == L"--lang" && i + 1 < args.size()) {
            value = std::wstring_view(args[i + 1]);
            remove = 2;
        } else if (arg.starts_with(L"--lang=")) {
            value = arg.substr(7);
            remove = 1;
        }
        if (!value)
            continue;
        const auto normalized = ape::normalize_language(ape::to_utf8(*value));
        if (!normalized) {
            bad_value = ape::to_utf8(*value);
            return false;
        }
        language = *normalized;
        args.erase(args.begin() + static_cast<std::ptrdiff_t>(i), args.begin() + static_cast<std::ptrdiff_t>(i + remove));
        --i;
    }
    return true;
}

} // namespace

int wmain(int argc, wchar_t* argv[])
{
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCtrlHandler(on_console_ctrl, TRUE);

    std::vector<wchar_t*> arguments(argv, argv + argc);
    std::string language = ape::system_language();
    std::string bad_language;
    const bool language_ok = extract_language(arguments, language, bad_language);
    ape::set_language(language);
    if (!language_ok) {
        say(stderr, "Error: unknown language {} (use en, zh-TW, ja or system)", bad_language);
        return kExitUsage;
    }

    std::span<wchar_t*> args(arguments);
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
    if (command == "tag")
        return run_tag(rest);

    const CommandSpec* spec = find_command(command);
    if (!spec) {
        say(stderr, "Error: unknown command {} (run ape-studio-cli help for help)", command);
        return kExitUsage;
    }
    const auto options = parse_options(*spec, rest);
    if (!options) {
        say(stderr, "Error: {0} (run ape-studio-cli help {1} for help)", options.error().message, spec->name);
        return kExitUsage;
    }
    return spec->command == Command::info ? run_info(*options) : run_jobs(*spec, *options);
}
