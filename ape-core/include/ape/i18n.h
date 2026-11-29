#pragma once

// 介面語言（繁體中文、英文、日文）。翻譯表由 lang/<語言>/LC_MESSAGES/ape-studio.po 在建置時產生，
// 與 GUI（Slint bundled translations）共用同一份 .po。原文（msgid）為英文。

#include <format>
#include <optional>
#include <string>
#include <string_view>

namespace ape {

// 支援的語言代碼："en"、"zh_TW"、"ja"（與 .po 的資料夾名稱相同）
inline constexpr std::string_view kLanguages[] = {"en", "zh_TW", "ja"};

// 把使用者輸入（"zh-TW"、"zh_tw"、"ja-JP"、"system" 等）轉成語言代碼；"system"／"auto"／空字串回傳系統語言
std::optional<std::string> normalize_language(std::string_view text);

// 依 Windows 使用者介面語言判斷：zh-TW／zh-HK／zh-MO／zh-Hant → zh_TW；ja → ja；其他 → en
std::string system_language();

// 設定目前語言（執行緒安全）；不支援的代碼改用 en
void set_language(std::string_view code);
std::string_view current_language();

// 翻譯；找不到時回傳原文
std::string_view tr(std::string_view msgid);

// 標記要翻譯、但在別處才呼叫 tr() 的字串（例如常數表）；本身不做任何事。
// tests/check-translations.ps1 會掃描 tr(、trf(、N_( 與 .slint 的 @tr( 以確認 .po 完整。
constexpr std::string_view N_(std::string_view msgid) { return msgid; }

// 翻譯後以 std::vformat 代入參數（翻譯的佔位符數量由 po2cpp 在建置時檢查）
template <typename... Args>
std::string trf(std::string_view msgid, const Args&... args)
{
    return std::vformat(tr(msgid), std::make_format_args(args...));
}

} // namespace ape
