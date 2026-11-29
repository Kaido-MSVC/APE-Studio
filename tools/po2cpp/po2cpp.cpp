// po2cpp：建置期工具，把 gettext .po 檔轉成 ape-core 使用的 C++ 翻譯表。
// GUI（Slint 的 bundled translations）與 CLI／ape-core 共用同一份 .po（規格：三語系共用翻譯表）。
//
// 用法：po2cpp <輸出.inc> <語言>=<檔案.po> [<語言>=<檔案.po> ...]
//
// - 只處理 msgid／msgstr（不使用 msgctxt 與複數形式）。
// - msgstr 為空的項目略過（執行時退回原文）。
// - 檢查 msgid 與 msgstr 的 {} 佔位符數量一致，不一致時建置失敗。
// - 輸出只含 ASCII：非 ASCII 位元組以八進位跳脫（\ooo 最多 3 位，不會吃到後面的字元）。

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <optional>
#include <print>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

struct Entry {
    std::string id;
    std::string str;
};

// 解析 "..." 字串字面值（含 C 跳脫），回傳內容；格式錯誤回傳 nullopt
std::optional<std::string> parse_quoted(std::string_view line)
{
    const auto begin = line.find('"');
    const auto end = line.rfind('"');
    if (begin == std::string_view::npos || end == begin)
        return std::nullopt;
    std::string out;
    for (std::size_t i = begin + 1; i < end; ++i) {
        char c = line[i];
        if (c != '\\') {
            out += c;
            continue;
        }
        if (++i >= end)
            return std::nullopt;
        switch (line[i]) {
        case 'n': out += '\n'; break;
        case 't': out += '\t'; break;
        case 'r': out += '\r'; break;
        case '"': out += '"'; break;
        case '\\': out += '\\'; break;
        default: return std::nullopt;
        }
    }
    return out;
}

int count_placeholders(std::string_view text)
{
    int count = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '{') {
            if (i + 1 < text.size() && text[i + 1] == '{') {
                ++i;
                continue;
            }
            ++count;
        }
    }
    return count;
}

std::optional<std::vector<Entry>> parse_po(const std::string& path, std::string_view lang)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        std::println(stderr, "po2cpp: 無法開啟 {}", path);
        return std::nullopt;
    }
    std::vector<Entry> entries;
    Entry current;
    enum class Field { none, id, str } field = Field::none;
    bool ok = true;
    int line_number = 0;

    auto flush = [&] {
        if (field == Field::none)
            return;
        if (!current.id.empty() && !current.str.empty()) {
            if (count_placeholders(current.id) != count_placeholders(current.str)) {
                std::println(stderr, "po2cpp: {}（{}）第 {} 行附近：佔位符數量不一致：\"{}\"", path, lang, line_number,
                             current.id);
                ok = false;
            }
            entries.push_back(current);
        }
        current = {};
        field = Field::none;
    };

    std::string line;
    while (std::getline(in, line)) {
        ++line_number;
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line_number == 1 && line.starts_with("\xEF\xBB\xBF"))
            line.erase(0, 3);
        const std::string_view view(line);
        if (view.empty() || view.starts_with("#")) {
            continue;
        }
        if (view.starts_with("msgctxt") || view.starts_with("msgid_plural") || view.starts_with("msgstr[")) {
            std::println(stderr, "po2cpp: {} 第 {} 行：不支援 msgctxt 與複數形式", path, line_number);
            return std::nullopt;
        }
        const auto text = parse_quoted(view);
        if (!text) {
            std::println(stderr, "po2cpp: {} 第 {} 行：字串格式錯誤", path, line_number);
            return std::nullopt;
        }
        if (view.starts_with("msgid")) {
            flush();
            field = Field::id;
            current.id = *text;
        } else if (view.starts_with("msgstr")) {
            field = Field::str;
            current.str = *text;
        } else if (view.starts_with("\"")) {
            (field == Field::id ? current.id : current.str) += *text;
        }
    }
    flush();
    if (!ok)
        return std::nullopt;

    std::ranges::sort(entries, {}, &Entry::id);
    const auto dup = std::ranges::adjacent_find(entries, {}, &Entry::id);
    if (dup != entries.end()) {
        std::println(stderr, "po2cpp: {} 有重複的 msgid：\"{}\"", path, dup->id);
        return std::nullopt;
    }
    return entries;
}

std::string escape(std::string_view text)
{
    std::string out;
    bool after_escape = false;
    for (const char ch : text) {
        const auto c = static_cast<unsigned char>(ch);
        // 跳脫之後緊接的數字也跳脫，避免 MSVC C4125（八進位跳脫後接數字）
        const bool plain = c >= 0x20 && c < 0x7F && c != '"' && c != '\\' && c != '?' &&
                           !(after_escape && c >= '0' && c <= '9');
        if (plain) {
            out += ch;
        } else {
            char buffer[8];
            std::snprintf(buffer, sizeof(buffer), "\\%03o", c);
            out += buffer;
        }
        after_escape = !plain;
    }
    return out;
}

} // namespace

int main(int argc, char** argv)
{
    if (argc < 3) {
        std::println(stderr, "用法：po2cpp <輸出.inc> <語言>=<檔案.po> ...");
        return 2;
    }

    std::vector<std::pair<std::string, std::vector<Entry>>> languages;
    for (int i = 2; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        const auto eq = arg.find('=');
        if (eq == std::string_view::npos)
            return 2;
        const std::string lang(arg.substr(0, eq));
        auto entries = parse_po(std::string(arg.substr(eq + 1)), lang);
        if (!entries)
            return 1;
        languages.emplace_back(lang, std::move(*entries));
    }

    std::string out = "// 由 tools/po2cpp 自動產生，請勿手動修改。\n";
    // std::array：翻譯尚未填寫時也能是 0 個項目（C 陣列不允許長度 0）
    for (std::size_t l = 0; l < languages.size(); ++l) {
        const auto& entries = languages[l].second;
        out += "static constexpr std::array<TranslationEntry, " + std::to_string(entries.size()) + "> kEntries" +
               std::to_string(l) + (entries.empty() ? "{};\n" : "{{\n");
        for (const auto& e : entries)
            out += "    {\"" + escape(e.id) + "\", \"" + escape(e.str) + "\"},\n";
        if (!entries.empty())
            out += "}};\n";
    }
    out += "static constexpr TranslationTable kTables[] = {\n";
    for (std::size_t l = 0; l < languages.size(); ++l)
        out += "    {\"" + escape(languages[l].first) + "\", kEntries" + std::to_string(l) + "},\n";
    out += "};\n";

    // 內容相同時不重寫，避免不必要的重新編譯
    {
        std::ifstream existing(argv[1], std::ios::binary);
        const std::string old((std::istreambuf_iterator<char>(existing)), std::istreambuf_iterator<char>());
        if (old == out)
            return 0;
    }
    std::ofstream file(argv[1], std::ios::binary | std::ios::trunc);
    file << out;
    return file ? 0 : 1;
}
