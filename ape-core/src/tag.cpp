#include "ape/tag.h"
#include "ape/i18n.h"
#include "internal.h"

// Monkey's Audio SDK
#include "All.h"
#include "APEInfo.h"
#include "IAPETag.h"
#include "MACLib.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstring>
#include <format>
#include <fstream>
#include <memory>
#include <span>

namespace fs = std::filesystem;

namespace ape {
namespace {

constexpr std::int64_t kFooterBytes = APE_TAG_FOOTER_BYTES;  // 32
constexpr std::int64_t kId3Bytes = 128;
constexpr std::int64_t kMaxCoverBytes = 64LL * 1024 * 1024;
constexpr std::int64_t kMaxCueBytes = 16LL * 1024 * 1024;

std::uint32_t load32(const unsigned char* p)
{
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

bool iequals(std::string_view a, std::string_view b)
{
    return std::ranges::equal(a, b, [](char x, char y) {
        auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
        return lower(x) == lower(y);
    });
}

bool contains_name(const std::vector<std::string>& names, std::string_view name)
{
    return std::ranges::any_of(names, [&](const std::string& n) { return iequals(n, name); });
}

// 讀取檔案中 [offset, offset + count) 的位元組
std::optional<std::vector<unsigned char>> read_range(const fs::path& file, std::int64_t offset, std::int64_t count)
{
    std::ifstream in(file, std::ios::binary);
    if (!in)
        return std::nullopt;
    std::vector<unsigned char> buffer(static_cast<std::size_t>(count));
    in.seekg(offset);
    in.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(count));
    if (in.gcount() != count)
        return std::nullopt;
    return buffer;
}

struct Footer {
    std::int32_t version = 0;
    std::int32_t size = 0;
    std::int32_t fields = 0;
    std::uint32_t flags = 0;
    bool has_header() const { return (flags & APE_TAG_FLAG_CONTAINS_HEADER) != 0; }
    std::int64_t total_bytes() const { return static_cast<std::int64_t>(size) + (has_header() ? kFooterBytes : 0); }
};

// 與 SDK APE_TAG_FOOTER::GetIsValid 相同的判斷
std::optional<Footer> parse_footer(const std::vector<unsigned char>& bytes, bool allow_header)
{
    if (bytes.size() != static_cast<std::size_t>(kFooterBytes) || std::memcmp(bytes.data(), "APETAGEX", 8) != 0)
        return std::nullopt;
    Footer footer;
    footer.version = static_cast<std::int32_t>(load32(&bytes[8]));
    footer.size = static_cast<std::int32_t>(load32(&bytes[12]));
    footer.fields = static_cast<std::int32_t>(load32(&bytes[16]));
    footer.flags = load32(&bytes[20]);
    const bool valid = footer.version <= CURRENT_APE_TAG_VERSION && footer.fields <= 65536 &&
                       footer.size >= kFooterBytes && footer.size - kFooterBytes <= APE_BYTES_IN_MEGABYTE * 256;
    if (!valid || (!allow_header && (footer.flags & APE_TAG_FLAG_IS_HEADER)))
        return std::nullopt;
    return footer;
}

// 檔尾標籤的配置。依 SDK CAPETag::Remove 的迴圈模擬「存檔時會被截掉的範圍」，
// 寫入前據此確認不會截到音訊資料。
struct Layout {
    std::int64_t file_size = 0;
    std::int64_t region_start = 0;  // SDK 存檔時截斷的位置
    bool has_id3 = false;           // 最外層有 ID3v1
    std::array<unsigned char, kId3Bytes> id3{};
    bool has_ape = false;           // 最外層有 APE 標籤
    int ape_version = 0;
    bool overlaps = false;          // 宣告的標籤大小超出檔案範圍
    bool corrupt = false;           // 欄位結構無法完整解析
    std::vector<std::string> ape_names;
};

// 依 SDK CAPETag::LoadField 的規則解析欄位，只取名稱並檢查結構
void parse_fields(const std::vector<unsigned char>& raw, int count, Layout& layout)
{
    std::size_t pos = 0;
    for (int i = 0; i < count; ++i) {
        const std::size_t remaining = raw.size() - pos;
        if (remaining < 8) {
            layout.corrupt = true;
            return;
        }
        const auto value_size = static_cast<std::int32_t>(load32(&raw[pos]));
        if (value_size < 1 || static_cast<std::size_t>(value_size) > remaining - 8) {
            layout.corrupt = true;
            return;
        }
        const std::size_t name_begin = pos + 8;
        const std::size_t max_name = remaining - 8 - static_cast<std::size_t>(value_size);
        std::size_t name_length = 0;
        bool terminated = false;
        for (; name_length < max_name; ++name_length) {
            const unsigned char c = raw[name_begin + name_length];
            if (c == 0) {
                terminated = true;
                break;
            }
            if (c < 0x20 || c > 0x7E)
                break;
        }
        if (!terminated) {
            layout.corrupt = true;
            return;
        }
        layout.ape_names.emplace_back(reinterpret_cast<const char*>(&raw[name_begin]), name_length);
        pos = name_begin + name_length + 1 + static_cast<std::size_t>(value_size);
    }
}

std::expected<Layout, Error> analyze_layout(const fs::path& file)
{
    Layout layout;
    std::error_code ec;
    layout.file_size = static_cast<std::int64_t>(fs::file_size(file, ec));
    if (ec)
        return std::unexpected(make_error(APE_ERROR_IO_READ, path_to_utf8(file)));

    std::int64_t end = layout.file_size;
    bool outermost = true;
    for (;;) {
        bool removed = false;

        // ID3v1
        if (end > kId3Bytes) {
            const auto id3 = read_range(file, end - kId3Bytes, kId3Bytes);
            if (!id3)
                return std::unexpected(make_error(APE_ERROR_IO_READ));
            if (std::memcmp(id3->data(), "TAG", 3) == 0) {
                if (outermost) {
                    layout.has_id3 = true;
                    std::ranges::copy(*id3, layout.id3.begin());
                }
                end -= kId3Bytes;
                removed = true;
            }
        }

        // APE 標籤
        if (end > kFooterBytes) {
            const auto bytes = read_range(file, end - kFooterBytes, kFooterBytes);
            if (!bytes)
                return std::unexpected(make_error(APE_ERROR_IO_READ));
            // 截斷範圍依 Remove 的規則（允許標頭旗標）；是否為有效標籤依 Analyze 的規則（不允許）
            if (const auto footer = parse_footer(*bytes, true)) {
                const bool real_tag = outermost && !(footer->flags & APE_TAG_FLAG_IS_HEADER);
                if (footer->total_bytes() > end) {
                    // SDK 的 Remove 在這種情況會因 Seek 失敗而無限迴圈，必須在交給 SDK 前攔下
                    layout.overlaps = true;
                    layout.has_ape = layout.has_ape || real_tag;
                    break;
                }
                if (real_tag) {
                    layout.has_ape = true;
                    layout.ape_version = footer->version;
                    const std::int64_t fields_offset = end - footer->total_bytes() + (footer->has_header() ? kFooterBytes : 0);
                    const auto raw = read_range(file, fields_offset, footer->size - kFooterBytes);
                    if (!raw)
                        layout.corrupt = true;
                    else
                        parse_fields(*raw, footer->fields, layout);
                }
                end -= footer->total_bytes();
                removed = true;
            }
        }

        outermost = false;
        if (!removed)
            break;
    }
    layout.region_start = end;
    return layout;
}

// APE 檔（3.98 以後有描述區塊）的音訊資料結尾位置；舊檔回傳 nullopt。
// 自行解析檔頭（與 SDK 的 APE_INFO_FILE_INFO 相同的計算），不經過 SDK：encode 的暫存檔副檔名不是 .ape，
// seek table 不完整的檔案也不應交給 SDK。
std::optional<std::int64_t> audio_end_offset(const fs::path& file)
{
    if (check_seek_table(file))
        return std::nullopt;
    const auto facts = detail::read_ape_header(file);
    if (!facts)
        return std::nullopt;
    return facts->audio_end;
}

// 與 SDK 的檔名分類一致（例如檔名 ".ape" 也會被 SDK 當成 APE）
bool is_ape_extension(const fs::path& file)
{
    return sdk_file_kind(file) == SdkFileKind::ape;
}

// 標籤操作的對象必須是 APE 或 APL；不允許把 APE 標籤加到 WAV 等其他檔案
std::optional<Error> check_tag_target(const fs::path& file)
{
    std::error_code ec;
    if (!fs::is_regular_file(file, ec))
        return make_error(errc::input_not_found, path_to_utf8(file));
    if (!is_ape_extension(file) && !is_apl_path(file))
        return make_error(errc::not_ape_file, path_to_utf8(file));
    if (const auto info = read_info(file); !info)
        return info.error();
    return std::nullopt;
}

// 寫入前檢查唯讀屬性與檔案鎖定（規格 5.5.2）
std::optional<Error> check_writable(const fs::path& file)
{
    const DWORD attributes = GetFileAttributesW(file.c_str());
    if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_READONLY))
        return make_error(errc::file_read_only, path_to_utf8(file));

    // 以不共用的讀寫方式試開：其他程式開著這個檔案時會失敗
    HANDLE handle = CreateFileW(file.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        const DWORD error = GetLastError();
        if (error == ERROR_SHARING_VIOLATION || error == ERROR_LOCK_VIOLATION)
            return make_error(APE_ERROR_OPENING_FILE_IN_USE, path_to_utf8(file));
        if (error == ERROR_ACCESS_DENIED)
            return make_error(APE_ERROR_UAC_PERMISSION, path_to_utf8(file));
        return make_error(APE_ERROR_IO_WRITE, trf("Win32 error {}", error));
    }
    CloseHandle(handle);
    return std::nullopt;
}

// 在暫存副本的檔尾附回 ID3v1。
bool write_tail(const fs::path& file, std::int64_t offset, const unsigned char* data, std::size_t size)
{
    HANDLE handle = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return false;
    LARGE_INTEGER position{};
    position.QuadPart = offset;
    bool ok = SetFilePointerEx(handle, position, nullptr, FILE_BEGIN) && SetEndOfFile(handle);
    DWORD written = 0;
    if (ok && size > 0)
        ok = WriteFile(handle, data, static_cast<DWORD>(size), &written, nullptr) && written == size;
    return CloseHandle(handle) && ok;
}

FieldType type_from_flags(int flags)
{
    switch (flags & TAG_FIELD_FLAG_DATA_TYPE_MASK) {
    case TAG_FIELD_FLAG_DATA_TYPE_TEXT_UTF8: return FieldType::text;
    case TAG_FIELD_FLAG_DATA_TYPE_BINARY: return FieldType::binary;
    case TAG_FIELD_FLAG_DATA_TYPE_EXTERNAL_INFO: return FieldType::external;
    default: return FieldType::reserved;
    }
}

std::string ansi_to_utf8(std::string_view text)
{
    if (text.empty())
        return {};
    const int size = MultiByteToWideChar(CP_ACP, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring wide(static_cast<std::size_t>(size), L'\0');
    MultiByteToWideChar(CP_ACP, 0, text.data(), static_cast<int>(text.size()), wide.data(), size);
    return to_utf8(wide);
}

std::vector<std::string> split_values(const char* data, int size, bool ansi)
{
    std::vector<std::string> values;
    std::string_view rest(data, static_cast<std::size_t>(size));
    while (!rest.empty()) {
        const auto nul = rest.find('\0');
        const std::string_view item = rest.substr(0, nul);
        values.push_back(ansi ? ansi_to_utf8(item) : std::string(item));
        if (nul == std::string_view::npos)
            break;
        rest.remove_prefix(nul + 1);
    }
    return values;
}

// SDK 讀取時會把 ID3v1 併入欄位清單。依規格只呈現實際的 APE 欄位：
//   - 同時有 APE 與 ID3v1：只取 APE 標籤內實際存在的欄位（同名時 SDK 已以 APE 值為準）
//   - 只有 ID3v1：保留轉換後的欄位，但略過 SDK 為空白 ID3 填入的 Genre=Undefined、Track=0
bool is_id3_filler(const Layout& layout, std::string_view name, std::string_view first_value)
{
    if (!layout.has_id3)
        return false;
    if (layout.has_ape)
        return !contains_name(layout.ape_names, name);
    return (iequals(name, "Genre") && first_value == "Undefined") || (iequals(name, "Track") && first_value == "0");
}

std::wstring wide_name(std::string_view name)
{
    return from_utf8(name);  // 名稱已檢查為 ASCII
}

} // namespace

std::string_view field_type_name(FieldType type)
{
    switch (type) {
    case FieldType::text: return "text";
    case FieldType::binary: return "binary";
    case FieldType::external: return "external";
    case FieldType::reserved: return "reserved";
    }
    return "unknown";
}

std::optional<Error> validate_field_name(std::string_view name)
{
    if (name.size() < 2 || name.size() > 255)
        return make_error(errc::invalid_field_name, trf("\"{}\" must be 2 to 255 characters long", name));
    for (const char c : name) {
        if (c < 0x20 || c > 0x7E)
            return make_error(errc::invalid_field_name, trf("\"{}\" may only contain printable ASCII characters", name));
    }
    for (const std::string_view reserved : {"ID3", "TAG", "OggS", "MP+"}) {
        if (iequals(name, reserved))
            return make_error(errc::invalid_field_name, trf("\"{}\" is a reserved APEv2 name", name));
    }
    return std::nullopt;
}

std::optional<Error> check_tag_region(const fs::path& ape_file)
{
    if (!is_ape_extension(ape_file) && !is_apl_path(ape_file))
        return std::nullopt;
    const auto layout = analyze_layout(ape_file);
    if (!layout)
        return layout.error();
    if (layout->overlaps)
        return make_error(errc::tag_overlaps_audio, path_to_utf8(ape_file));
    if (const auto audio_end = audio_end_offset(ape_file); audio_end && layout->region_start < *audio_end)
        return make_error(errc::tag_overlaps_audio, path_to_utf8(ape_file));
    return std::nullopt;
}

std::expected<TagInfo, Error> read_tags(const fs::path& file)
{
    if (auto error = check_tag_target(file))
        return std::unexpected(*std::move(error));
    const auto layout = analyze_layout(file);
    if (!layout)
        return std::unexpected(layout.error());

    TagInfo info;
    info.has_ape_tag = layout->has_ape;
    info.ape_tag_version = layout->ape_version;
    info.has_id3v1 = layout->has_id3;
    info.tag_bytes = layout->file_size - layout->region_start;
    info.corrupt = layout->corrupt || layout->overlaps;
    if (layout->overlaps)
        return info;  // 標籤範圍異常，不交給 SDK 解析

    std::unique_ptr<APE::IAPEIO> io(CreateIAPEIO());
    if (io->Open(file.c_str(), true) != APE_ERROR_SUCCESS)
        return std::unexpected(make_error(APE_ERROR_IO_READ, path_to_utf8(file)));
    std::unique_ptr<APE::IAPETag> tag(CreateIAPETagFromIO(io.get(), true, true));

    for (int i = 0;; ++i) {
        APE::IAPETagField* field = tag->GetTagField(i);
        if (field == nullptr)
            break;
        TagField out;
        out.name = to_utf8(field->GetFieldName());
        out.read_only = field->GetIsReadOnly();
        const bool legacy = layout->ape_version < 2000 && contains_name(layout->ape_names, out.name);
        out.type = legacy ? FieldType::text : type_from_flags(field->GetFieldFlags());
        const char* value = field->GetFieldValue();
        const int size = field->GetFieldValueSize();
        if (out.type == FieldType::text || out.type == FieldType::external)
            out.values = split_values(value, size, legacy);
        else
            out.data.assign(reinterpret_cast<const unsigned char*>(value),
                            reinterpret_cast<const unsigned char*>(value) + size);

        if (is_id3_filler(*layout, out.name, out.values.empty() ? std::string_view() : out.values.front()))
            continue;
        if (!layout->has_ape && layout->has_id3)
            out.source = "id3v1";
        info.fields.push_back(std::move(out));
    }
    return info;
}

std::optional<Error> check_tag_write_supported(const fs::path& file)
{
    if (is_apl_path(file))
        return make_error(errc::apl_read_only, path_to_utf8(file));
    if (!audio_end_offset(file))
        return make_error(errc::tag_legacy_format, path_to_utf8(file));
    return std::nullopt;
}

std::expected<TagWriteResult, Error> write_tags(const fs::path& file, const TagEdit& edit)
{
    if (auto error = check_tag_target(file))
        return std::unexpected(*std::move(error));
    if (auto error = check_tag_write_supported(file))
        return std::unexpected(*std::move(error));
    return detail::write_tags_transaction(file, edit, {detail::write_tags_unchecked,
        [](const fs::path& target, const fs::path& staged, const fs::path& backup) -> DWORD {
            return ReplaceFileW(target.c_str(), staged.c_str(), backup.c_str(), 0, nullptr, nullptr)
                ? ERROR_SUCCESS : GetLastError();
        }});
}

std::expected<TagWriteResult, Error> detail::write_tags_transaction(const fs::path& file, const TagEdit& edit,
                                                                   const TagTransactionOps& ops)
{
    if (auto error = check_writable(file))
        return std::unexpected(*std::move(error));

    std::error_code error;
    const auto target = fs::canonical(file, error);
    if (error)
        return std::unexpected(make_error(errc::tag_write, path_to_utf8(file)));
    const auto original_id = file_id(target);
    if (!original_id || file_id(file) != original_id)
        return std::unexpected(make_error(errc::tag_changed, path_to_utf8(file)));

    // 複製與編輯期間禁止其他寫入，保留刪除共享以便 ReplaceFileW 完成同磁碟區提交。
    HANDLE handle = CreateFileW(target.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        const DWORD code = GetLastError();
        return std::unexpected(make_error(code == ERROR_SHARING_VIOLATION ? APE_ERROR_OPENING_FILE_IN_USE
                                         : code == ERROR_ACCESS_DENIED ? APE_ERROR_UAC_PERMISSION : errc::tag_write,
                                         trf("Win32 error {}", code)));
    }
    std::unique_ptr<void, decltype(&CloseHandle)> original(handle, CloseHandle);
    BY_HANDLE_FILE_INFORMATION initial{};
    if (!GetFileInformationByHandle(original.get(), &initial))
        return std::unexpected(make_error(errc::tag_write, trf("Win32 error {}", GetLastError())));
    if (initial.nNumberOfLinks != 1)
        return std::unexpected(make_error(errc::tag_multiple_links, path_to_utf8(file)));
    if (file_id(target) != original_id || file_id(file) != original_id)
        return std::unexpected(make_error(errc::tag_changed, path_to_utf8(file)));

    const auto staging = make_staging_directory(target, error);
    if (error)
        return std::unexpected(make_error(errc::tag_write, path_to_utf8(target.parent_path())));
    const auto staged = staging / L"edited.ape";
    const auto backup = staging / L"original.ape";
    using Result = std::expected<TagWriteResult, Error>;
    auto clean = [&](Result result, bool committed = false) -> Result {
        std::error_code cleanup_error;
        fs::remove(staged, cleanup_error);
        if (!cleanup_error && committed)
            fs::remove(backup, cleanup_error);
        if (!cleanup_error) {
            // NTFS 可能等待仍開啟的檔案完成刪除。只重試這個空目錄，保留實際清理失敗的回報。
            for (int retries = 0;; ++retries) {
                fs::remove(staging, cleanup_error);
                if (cleanup_error != std::errc::directory_not_empty || retries == 5)
                    break;
                Sleep(20);
            }
        }
        if (!cleanup_error)
            return result;
        auto detail = path_to_utf8(staging) + " (" + std::to_string(cleanup_error.value()) + ")";
        if (!result)
            detail += "\n" + result.error().message;
        return std::unexpected(make_error(committed ? errc::tag_backup_retained : errc::temporary_cleanup,
                                         std::move(detail)));
    };

    Result edited;
    try {
        if (!CopyFileW(target.c_str(), staged.c_str(), TRUE))
            return clean(std::unexpected(make_error(errc::tag_write, trf("Win32 error {}", GetLastError()))));
        edited = ops.edit_staged(staged, edit);
        if (!edited)
            return clean(std::move(edited));
    } catch (const std::bad_alloc&) {
        return clean(std::unexpected(make_error(APE_ERROR_INSUFFICIENT_MEMORY)));
    } catch (const fs::filesystem_error& failure) {
        return clean(std::unexpected(make_error(errc::tag_write, failure.what())));
    }
    {
        HANDLE staged_handle = CreateFileW(staged.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                                          FILE_ATTRIBUTE_NORMAL, nullptr);
        if (staged_handle == INVALID_HANDLE_VALUE)
            return clean(std::unexpected(make_error(errc::tag_write, trf("Win32 error {}", GetLastError()))));
        const DWORD flush_error = FlushFileBuffers(staged_handle) ? ERROR_SUCCESS : GetLastError();
        const DWORD close_error = CloseHandle(staged_handle) ? ERROR_SUCCESS : GetLastError();
        if (flush_error || close_error)
            return clean(std::unexpected(make_error(errc::tag_write, trf("Win32 error {}", flush_error ? flush_error : close_error))));
    }

    BY_HANDLE_FILE_INFORMATION before_replace{};
    if (!GetFileInformationByHandle(original.get(), &before_replace) || before_replace.nNumberOfLinks != 1 ||
        file_id(target) != original_id || file_id(file) != original_id)
        return clean(std::unexpected(make_error(errc::tag_changed, path_to_utf8(file))));
    const auto staged_id = file_id(staged);
    if (!staged_id)
        return clean(std::unexpected(make_error(errc::tag_write, path_to_utf8(staged))));
    const DWORD replace_error = ops.replace(target, staged, backup);
    original.reset();
    if (replace_error == ERROR_SUCCESS) {
        if (file_id(backup) != original_id || file_id(target) != staged_id)
            return std::unexpected(make_error(errc::tag_recovery, path_to_utf8(staging)));
        return clean(std::move(edited), true);
    }

    const auto replacement_failure = std::unexpected(make_error(errc::tag_write, trf("Win32 error {}", replace_error)));
    // ReplaceFileW 失敗後可能已把原檔移到備份。回復時不得取代該路徑的新檔案。
    if (file_id(backup) == original_id) {
        if (MoveFileExW(backup.c_str(), target.c_str(), MOVEFILE_WRITE_THROUGH))
            return clean(replacement_failure);
        const DWORD recovery_error = GetLastError();
        return std::unexpected(make_error(errc::tag_recovery,
            path_to_utf8(backup) + " (" + trf("Win32 error {}", recovery_error) + ")"));
    }
    if (replace_error == ERROR_UNABLE_TO_MOVE_REPLACEMENT_2 || file_id(target) != original_id)
        return std::unexpected(make_error(errc::tag_recovery, path_to_utf8(staging)));
    return clean(replacement_failure);
}

std::expected<TagWriteResult, Error> detail::write_tags_unchecked(const fs::path& file, const TagEdit& edit)
{
    for (const auto& item : edit.set_text) {
        if (auto error = validate_field_name(item.name))
            return std::unexpected(*std::move(error));
    }
    for (const auto& item : edit.set_binary) {
        if (auto error = validate_field_name(item.name))
            return std::unexpected(*std::move(error));
    }
    if (auto error = check_writable(file))
        return std::unexpected(*std::move(error));

    const auto layout = analyze_layout(file);
    if (!layout)
        return std::unexpected(layout.error());
    if (layout->overlaps)
        return std::unexpected(make_error(errc::tag_overlaps_audio, path_to_utf8(file)));
    // SDK 存檔時會把檔案截到 region_start：必須能可靠取得音訊結尾，且截斷位置不在音訊範圍內。
    // APL 依規格唯讀；舊版 APE（沒有描述區塊）無法證明截斷位置，一律拒絕，不交給 SDK。
    if (is_apl_path(file))
        return std::unexpected(make_error(errc::apl_read_only, path_to_utf8(file)));
    const auto audio_end = audio_end_offset(file);
    if (!audio_end)
        return std::unexpected(make_error(errc::tag_legacy_format, path_to_utf8(file)));
    if (layout->region_start < *audio_end)
        return std::unexpected(make_error(errc::tag_overlaps_audio, path_to_utf8(file)));
    if (layout->corrupt && !edit.clear)
        return std::unexpected(make_error(errc::corrupt_tag, path_to_utf8(file)));

    TagWriteResult result;
    result.id3v1_present = layout->has_id3;
    {
        std::unique_ptr<APE::IAPETag> tag(CreateIAPETagFromFilename(file.c_str(), true));
        if (!tag)
            return std::unexpected(make_error(errc::tag_write, path_to_utf8(file)));

        // 移除 SDK 由 ID3v1 帶入、但 APE 標籤沒有的欄位
        for (int i = 0;;) {
            APE::IAPETagField* field = tag->GetTagField(i);
            if (field == nullptr)
                break;
            const std::string name = to_utf8(field->GetFieldName());
            const auto values = split_values(field->GetFieldValue(), field->GetFieldValueSize(), false);
            if (is_id3_filler(*layout, name, values.empty() ? std::string_view() : values.front())) {
                if (tag->RemoveField(i) != APE_ERROR_SUCCESS)
                    return std::unexpected(make_error(errc::tag_write, name));
            } else {
                // Save 固定寫 APEv2。保留原欄位旗標，並把 APEv1 的 ANSI 值轉成 UTF-8。
                if (!edit.clear && layout->ape_version == 1000 && contains_name(layout->ape_names, name)) {
                    const auto value = ansi_to_utf8({field->GetFieldValue(),
                                                    static_cast<std::size_t>(field->GetFieldValueSize())});
                    if (value.empty())
                        return std::unexpected(make_error(errc::tag_write, name));
                    const int flags = (field->GetFieldFlags() & ~TAG_FIELD_FLAG_DATA_TYPE_MASK) |
                                      TAG_FIELD_FLAG_DATA_TYPE_TEXT_UTF8;
                    tag->SetIgnoreReadOnly(true);
                    const int code = tag->SetFieldBinary(wide_name(name).c_str(), value.data(),
                                                         static_cast<APE::intn>(value.size()), flags);
                    tag->SetIgnoreReadOnly(false);
                    if (code != APE_ERROR_SUCCESS)
                        return std::unexpected(make_error(errc::tag_write, name));
                }
                ++i;
            }
        }

        auto check_read_only = [&](std::string_view name) -> std::optional<Error> {
            APE::IAPETagField* field = tag->GetTagField(wide_name(name).c_str());
            if (field != nullptr && field->GetIsReadOnly())
                return make_error(errc::read_only_field, std::string(name));
            return std::nullopt;
        };

        if (edit.clear) {
            for (int i = 0; APE::IAPETagField* field = tag->GetTagField(i); ++i) {
                if (field->GetIsReadOnly() && !layout->corrupt)
                    return std::unexpected(make_error(errc::read_only_field, to_utf8(field->GetFieldName())));
            }
            if (tag->ClearFields() != APE_ERROR_SUCCESS)
                return std::unexpected(make_error(errc::tag_write, path_to_utf8(file)));
        }
        auto remove_field = [&](std::string_view name) {
            const auto sdk_name = wide_name(name);
            return !tag->GetTagField(sdk_name.c_str()) || tag->RemoveField(sdk_name.c_str()) == APE_ERROR_SUCCESS;
        };
        for (const auto& name : edit.remove) {
            if (auto error = check_read_only(name))
                return std::unexpected(*std::move(error));
            if (!remove_field(name))
                return std::unexpected(make_error(errc::tag_write, name));
        }
        for (const auto& item : edit.set_text) {
            if (auto error = check_read_only(item.name))
                return std::unexpected(*std::move(error));
            std::string joined;
            for (std::size_t i = 0; i < item.values.size(); ++i) {
                if (i > 0)
                    joined += '\0';
                joined += item.values[i];
            }
            if (joined.empty()) {
                if (!remove_field(item.name))
                    return std::unexpected(make_error(errc::tag_write, item.name));
                continue;
            }
            if (tag->SetFieldBinary(wide_name(item.name).c_str(), joined.data(), static_cast<APE::intn>(joined.size()),
                                    TAG_FIELD_FLAG_DATA_TYPE_TEXT_UTF8) != APE_ERROR_SUCCESS)
                return std::unexpected(make_error(errc::tag_write, item.name));
        }
        for (const auto& item : edit.set_binary) {
            if (auto error = check_read_only(item.name))
                return std::unexpected(*std::move(error));
            if (tag->SetFieldBinary(wide_name(item.name).c_str(), item.data.data(),
                                    static_cast<APE::intn>(item.data.size()),
                                    TAG_FIELD_FLAG_DATA_TYPE_BINARY) != APE_ERROR_SUCCESS)
                return std::unexpected(make_error(errc::tag_write, item.name));
        }

        while (tag->GetTagField(result.field_count) != nullptr)
            ++result.field_count;

        if (tag->Save(false) != APE_ERROR_SUCCESS)
            return std::unexpected(make_error(errc::tag_write, path_to_utf8(file)));
    }

    if (layout->has_id3) {
        if (edit.keep_id3v1) {
            std::error_code size_error;
            const auto size = fs::file_size(file, size_error);
            if (size_error || size > INT64_MAX ||
                !write_tail(file, static_cast<std::int64_t>(size), layout->id3.data(), layout->id3.size()))
                return std::unexpected(make_error(errc::tag_write, std::string(tr("Cannot append the ID3v1 tag back"))));
        } else {
            result.id3v1_removed = true;
        }
    }
    const auto saved = analyze_layout(file);
    if (!saved || saved->overlaps || saved->corrupt || saved->region_start != layout->region_start ||
        saved->ape_names.size() != static_cast<std::size_t>(result.field_count) ||
        saved->has_id3 != (layout->has_id3 && edit.keep_id3v1))
        return std::unexpected(make_error(errc::tag_write, path_to_utf8(file)));
    return result;
}

std::string detail::detect_image_extension(std::span<const unsigned char> d)
{
    auto starts = [&](std::initializer_list<unsigned char> magic, std::size_t offset = 0) {
        return d.size() >= offset + magic.size() && std::equal(magic.begin(), magic.end(), d.begin() + static_cast<std::ptrdiff_t>(offset));
    };
    if (starts({0xFF, 0xD8, 0xFF}))
        return ".jpg";
    if (starts({0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A}))
        return ".png";
    if (starts({'G', 'I', 'F', '8'}))
        return ".gif";
    if (starts({'B', 'M'}))
        return ".bmp";
    if (starts({'R', 'I', 'F', 'F'}) && starts({'W', 'E', 'B', 'P'}, 8))
        return ".webp";
    return {};
}

std::expected<std::vector<unsigned char>, Error> make_cover_value(const fs::path& image)
{
    std::error_code ec;
    const auto size = fs::file_size(image, ec);
    if (ec)
        return std::unexpected(make_error(errc::input_not_found, path_to_utf8(image)));
    if (size == 0 || static_cast<std::int64_t>(size) > kMaxCoverBytes)
        return std::unexpected(make_error(errc::invalid_image, std::string(tr("The image must be between 1 byte and 64 MB"))));
    auto data = read_range(image, 0, static_cast<std::int64_t>(size));
    if (!data)
        return std::unexpected(make_error(APE_ERROR_IO_READ, path_to_utf8(image)));

    // 依檔案內容判斷格式，不信任副檔名
    const auto& d = *data;
    const std::string extension = detail::detect_image_extension(d);
    if (extension.empty())
        return std::unexpected(make_error(errc::invalid_image, std::string(tr("Only JPEG, PNG, GIF, BMP and WebP are supported"))));

    std::vector<unsigned char> value(extension.begin(), extension.end());
    value.push_back(0);
    value.insert(value.end(), d.begin(), d.end());
    return value;
}

std::expected<CoverImage, Error> parse_cover_value(const std::vector<unsigned char>& value)
{
    const auto nul = std::ranges::find(value, 0);
    if (nul == value.end() || std::distance(value.begin(), nul) > 512)
        return std::unexpected(make_error(errc::invalid_image, std::string(tr("The cover field is malformed"))));

    CoverImage cover;
    cover.data.assign(nul + 1, value.end());
    if (cover.data.empty())
        return std::unexpected(make_error(errc::invalid_image, std::string(tr("The cover field contains no image data"))));

    // 前段為副檔名（新格式）或檔名（舊格式），取最後一個點之後的部分
    const std::string prefix(value.begin(), nul);
    const auto dot = prefix.rfind('.');
    std::string extension = dot == std::string::npos ? prefix : prefix.substr(dot + 1);
    std::ranges::transform(extension, extension.begin(), [](char c) {
        return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    });
    const bool safe = !extension.empty() && extension.size() <= 5 &&
                      std::ranges::all_of(extension, [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); });
    cover.extension = safe ? "." + extension : ".bin";
    if (cover.extension == ".jpeg")
        cover.extension = ".jpg";
    return cover;
}

std::optional<CueEncoding> parse_cue_encoding(std::string_view text)
{
    if (iequals(text, "auto"))
        return CueEncoding{};
    if (iequals(text, "utf8") || iequals(text, "utf-8"))
        return CueEncoding{CueEncoding::Kind::utf8, CP_UTF8};
    if (iequals(text, "ansi"))
        return CueEncoding{CueEncoding::Kind::ansi, 0};
    if (text.size() > 2 && iequals(text.substr(0, 2), "cp"))
        text.remove_prefix(2);
    unsigned codepage = 0;
    const auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), codepage);
    if (ec != std::errc() || ptr != text.data() + text.size() || codepage == 0 || !IsValidCodePage(codepage))
        return std::nullopt;
    return CueEncoding{CueEncoding::Kind::codepage, codepage};
}

std::expected<CueText, Error> read_cue_file(const fs::path& cue, CueEncoding encoding)
{
    std::error_code ec;
    const auto size = fs::file_size(cue, ec);
    if (ec)
        return std::unexpected(make_error(errc::input_not_found, path_to_utf8(cue)));
    if (static_cast<std::int64_t>(size) > kMaxCueBytes)
        return std::unexpected(make_error(errc::cue_decode, std::string(tr("The CUE file is larger than 16 MB"))));
    const auto bytes = size > 0 ? read_range(cue, 0, static_cast<std::int64_t>(size))
                                : std::optional<std::vector<unsigned char>>(std::in_place);
    if (!bytes)
        return std::unexpected(make_error(APE_ERROR_IO_READ, path_to_utf8(cue)));
    const std::string_view raw(reinterpret_cast<const char*>(bytes->data()), bytes->size());
    auto decoded = detail::decode_text(raw, encoding);
    if (!decoded.utf8)
        return std::unexpected(make_error(errc::cue_decode, decoded.encoding));
    if (decoded.utf8->find('\0') != std::string::npos)
        return std::unexpected(make_error(errc::cue_decode, std::string(tr("The content contains NUL characters"))));
    return CueText{*std::move(decoded.utf8), std::move(decoded.encoding)};
}

detail::DecodedText detail::decode_text(std::string_view raw, CueEncoding encoding)
{
    auto decode = [](std::string_view text, unsigned codepage) -> std::optional<std::wstring> {
        if (text.empty())
            return std::wstring();
        DWORD flags = MB_ERR_INVALID_CHARS;
        int length = MultiByteToWideChar(codepage, flags, text.data(), static_cast<int>(text.size()), nullptr, 0);
        if (length == 0 && GetLastError() == ERROR_INVALID_FLAGS) {
            flags = 0;  // 部分字碼頁不支援 MB_ERR_INVALID_CHARS
            length = MultiByteToWideChar(codepage, flags, text.data(), static_cast<int>(text.size()), nullptr, 0);
        }
        if (length == 0)
            return std::nullopt;
        std::wstring wide(static_cast<std::size_t>(length), L'\0');
        MultiByteToWideChar(codepage, flags, text.data(), static_cast<int>(text.size()), wide.data(), length);
        return wide;
    };

    DecodedText result;
    std::optional<std::wstring> wide;
    const bool utf8_bom = raw.starts_with("\xEF\xBB\xBF");
    if (encoding.kind == CueEncoding::Kind::automatic && raw.size() >= 2 &&
        (raw.starts_with("\xFF\xFE") || raw.starts_with("\xFE\xFF"))) {
        // UTF-16（依 BOM）
        const bool big_endian = raw.starts_with("\xFE\xFF");
        std::wstring text;
        for (std::size_t i = 2; i + 1 < raw.size(); i += 2) {
            const auto lo = static_cast<unsigned char>(raw[big_endian ? i + 1 : i]);
            const auto hi = static_cast<unsigned char>(raw[big_endian ? i : i + 1]);
            text.push_back(static_cast<wchar_t>(lo | (hi << 8)));
        }
        wide = std::move(text);
        result.encoding = big_endian ? "utf16be" : "utf16le";
    } else if (encoding.kind == CueEncoding::Kind::utf8 ||
               (encoding.kind == CueEncoding::Kind::automatic && (utf8_bom || decode(raw, CP_UTF8)))) {
        wide = decode(utf8_bom ? raw.substr(3) : raw, CP_UTF8);
        result.encoding = "utf8";
    } else {
        const unsigned codepage = encoding.kind == CueEncoding::Kind::codepage ? encoding.codepage : GetACP();
        wide = decode(raw, codepage);
        result.encoding = encoding.kind == CueEncoding::Kind::codepage ? std::format("cp{}", codepage)
                                                                       : std::format("ansi(cp{})", codepage);
    }
    if (wide)
        result.utf8 = to_utf8(*wide);
    return result;
}

} // namespace ape
