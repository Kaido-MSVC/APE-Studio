#include "ape/i18n.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <span>

namespace ape {
namespace {

struct TranslationEntry {
    std::string_view id;
    std::string_view str;
};

struct TranslationTable {
    std::string_view language;
    std::span<const TranslationEntry> entries;
};

#include "translations.inc"  // 由 po2cpp 產生

std::atomic<const TranslationTable*> g_table{nullptr};  // nullptr = 英文（原文）

std::string lower_dash(std::string_view text)
{
    std::string out;
    for (const char c : text)
        out += c == '_' ? '-' : static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    return out;
}

} // namespace

std::string system_language()
{
    wchar_t name[LOCALE_NAME_MAX_LENGTH] = {};
    // 依使用者介面語言（顯示語言），不依地區格式
    ULONG count = 0;
    ULONG size = LOCALE_NAME_MAX_LENGTH;
    std::wstring locale;
    if (GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, name, &size) && name[0] != 0)
        locale = name;  // 多個語言以 NUL 分隔，取第一個
    else if (GetUserDefaultLocaleName(name, LOCALE_NAME_MAX_LENGTH) > 0)
        locale = name;

    std::string lowered;
    for (const wchar_t c : locale)
        lowered += static_cast<char>(c < 128 ? (c >= L'A' && c <= L'Z' ? c - L'A' + L'a' : c) : '?');
    if (lowered.starts_with("zh-tw") || lowered.starts_with("zh-hk") || lowered.starts_with("zh-mo") ||
        lowered.starts_with("zh-hant"))
        return "zh_TW";
    if (lowered.starts_with("ja"))
        return "ja";
    return "en";
}

std::optional<std::string> normalize_language(std::string_view text)
{
    const std::string key = lower_dash(text);
    if (key.empty() || key == "system" || key == "auto")
        return system_language();
    if (key == "en" || key.starts_with("en-"))
        return "en";
    if (key == "zh-tw" || key == "zh-hant" || key == "zh-hant-tw" || key == "zh-hk")
        return "zh_TW";
    if (key == "ja" || key == "ja-jp")
        return "ja";
    return std::nullopt;
}

void set_language(std::string_view code)
{
    const TranslationTable* found = nullptr;
    for (const auto& table : kTables) {
        if (table.language == code)
            found = &table;
    }
    g_table.store(found);
}

std::string_view current_language()
{
    const TranslationTable* table = g_table.load();
    return table ? table->language : std::string_view("en");
}

std::string_view tr(std::string_view msgid)
{
    const TranslationTable* table = g_table.load();
    if (table == nullptr)
        return msgid;
    const auto it = std::ranges::lower_bound(table->entries, msgid, {}, &TranslationEntry::id);
    if (it != table->entries.end() && it->id == msgid)
        return it->str;
    return msgid;
}

} // namespace ape
