#include "settings.h"

#include "ape/core.h"
#include "ape/tag.h"

#include <windows.h>
#include <shlobj.h>

#include <algorithm>
#include <charconv>
#include <fstream>
#include <map>
#include <string_view>

namespace fs = std::filesystem;

namespace ape_gui {
namespace {

fs::path known_folder(REFKNOWNFOLDERID id)
{
    PWSTR path = nullptr;
    fs::path result;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &path)))
        result = path;
    CoTaskMemFree(path);
    return result;
}

int to_int(const std::map<std::string, std::string>& values, const std::string& key, int fallback, int lo, int hi)
{
    const auto it = values.find(key);
    if (it == values.end())
        return fallback;
    int value = fallback;
    const auto& text = it->second;
    const auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (ec != std::errc() || value < lo || value > hi)
        return fallback;
    return value;
}

bool to_bool(const std::map<std::string, std::string>& values, const std::string& key, bool fallback)
{
    const auto it = values.find(key);
    return it == values.end() ? fallback : it->second == "1";
}

fs::path to_path(const std::map<std::string, std::string>& values, const std::string& key)
{
    const auto it = values.find(key);
    return it == values.end() ? fs::path() : fs::path(ape::from_utf8(it->second));
}

} // namespace

AppPaths app_paths()
{
    AppPaths paths;
    wchar_t buffer[MAX_PATH * 2] = {};
    if (GetEnvironmentVariableW(L"APE_STUDIO_DATA_DIR", buffer, static_cast<DWORD>(std::size(buffer))) > 0) {
        paths.roaming = paths.local = fs::path(buffer);
    } else {
        paths.roaming = known_folder(FOLDERID_RoamingAppData) / L"APE Studio";
        paths.local = known_folder(FOLDERID_LocalAppData) / L"APE Studio";
    }
    std::error_code ec;
    fs::create_directories(paths.roaming, ec);
    fs::create_directories(paths.local, ec);
    return paths;
}

AppSettings load_settings(const AppPaths& paths)
{
    std::map<std::string, std::string> values;
    std::ifstream in(paths.roaming / L"settings.ini", std::ios::binary);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        const auto eq = line.find('=');
        if (eq != std::string::npos && eq > 0)
            values[line.substr(0, eq)] = line.substr(eq + 1);
    }

    AppSettings s;
    s.theme = to_int(values, "theme", s.theme, 0, 2);
    s.transparency = to_int(values, "transparency", s.transparency, 0, 2);
    s.renderer = to_int(values, "renderer", s.renderer, 0, 2);
    if (const auto it = values.find("language"); it != values.end() &&
        (it->second == "system" || it->second == "en" || it->second == "zh_TW" || it->second == "ja"))
        s.language = it->second;
    s.jobs = to_int(values, "jobs", s.jobs, 0, 64);
    s.threads = to_int(values, "threads", s.threads, 1, 32);
    s.open_output_when_done = to_bool(values, "open_output_when_done", s.open_output_when_done);
    s.import_tags = to_bool(values, "import_tags", s.import_tags);
    s.mode = to_int(values, "mode", s.mode, 0, 3);
    s.level = to_int(values, "level", s.level, 0, 4);
    s.verify_mode = to_int(values, "verify_mode", s.verify_mode, 0, 1);
    s.custom_output = to_bool(values, "custom_output", s.custom_output);
    s.output_folder = to_path(values, "output_folder");
    s.overwrite = to_int(values, "overwrite", s.overwrite, 0, 3);
    s.recursive = to_bool(values, "recursive", s.recursive);
    s.cue_encoding = to_int(values, "cue_encoding", s.cue_encoding, 0, 6);
    s.keep_id3v1 = to_bool(values, "keep_id3v1", s.keep_id3v1);
    s.last_input_folder = to_path(values, "last_input_folder");
    s.last_tag_folder = to_path(values, "last_tag_folder");
    s.last_export_folder = to_path(values, "last_export_folder");
    return s;
}

void save_settings(const AppPaths& paths, const AppSettings& s)
{
    std::string text;
    auto put = [&](std::string_view key, const std::string& value) {
        // 值不含換行（路徑與數字），保險起見仍去除
        std::string clean = value;
        std::erase_if(clean, [](char c) { return c == '\r' || c == '\n'; });
        text += std::string(key) + "=" + clean + "\n";
    };
    auto put_int = [&](std::string_view key, int value) { put(key, std::to_string(value)); };
    auto put_bool = [&](std::string_view key, bool value) { put(key, value ? "1" : "0"); };

    put_int("theme", s.theme);
    put_int("transparency", s.transparency);
    put_int("renderer", s.renderer);
    put("language", s.language);
    put_int("jobs", s.jobs);
    put_int("threads", s.threads);
    put_bool("open_output_when_done", s.open_output_when_done);
    put_bool("import_tags", s.import_tags);
    put_int("mode", s.mode);
    put_int("level", s.level);
    put_int("verify_mode", s.verify_mode);
    put_bool("custom_output", s.custom_output);
    put("output_folder", ape::path_to_utf8(s.output_folder));
    put_int("overwrite", s.overwrite);
    put_bool("recursive", s.recursive);
    put_int("cue_encoding", s.cue_encoding);
    put_bool("keep_id3v1", s.keep_id3v1);
    put("last_input_folder", ape::path_to_utf8(s.last_input_folder));
    put("last_tag_folder", ape::path_to_utf8(s.last_tag_folder));
    put("last_export_folder", ape::path_to_utf8(s.last_export_folder));

    // 暫存檔＋改名，寫到一半中斷也不會留下殘缺的設定檔
    ape::write_file(paths.roaming / L"settings.ini", std::vector<unsigned char>(text.begin(), text.end()),
                    ape::OverwritePolicy::overwrite);
}

} // namespace ape_gui
