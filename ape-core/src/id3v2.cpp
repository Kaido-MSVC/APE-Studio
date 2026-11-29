#include "id3v2.h"

#include "ape/i18n.h"

#include <algorithm>
#include <optional>
#include <string_view>

namespace ape::id3v2 {
namespace {

using Bytes = std::span<const unsigned char>;
constexpr std::size_t npos = static_cast<std::size_t>(-1);

std::uint32_t be32(Bytes b, std::size_t pos)
{
    return (static_cast<std::uint32_t>(b[pos]) << 24) | (static_cast<std::uint32_t>(b[pos + 1]) << 16) |
           (static_cast<std::uint32_t>(b[pos + 2]) << 8) | static_cast<std::uint32_t>(b[pos + 3]);
}

// syncsafe 整數：每個位元組只用低 7 位元；最高位元為 1 時不是有效的 syncsafe 值
std::optional<std::uint32_t> syncsafe32(Bytes b, std::size_t pos)
{
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        if (b[pos + i] & 0x80)
            return std::nullopt;
        value = (value << 7) | b[pos + i];
    }
    return value;
}

// 還原 unsynchronisation：FF 00 → FF
std::vector<unsigned char> resync(Bytes in)
{
    std::vector<unsigned char> out;
    out.reserve(in.size());
    for (std::size_t i = 0; i < in.size(); ++i) {
        out.push_back(in[i]);
        if (in[i] == 0xFF && i + 1 < in.size() && in[i + 1] == 0x00)
            ++i;
    }
    return out;
}

void append_utf8(std::string& out, char32_t c)
{
    if (c < 0x80) {
        out.push_back(static_cast<char>(c));
    } else if (c < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (c >> 6)));
        out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
    } else if (c < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (c >> 12)));
        out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (c >> 18)));
        out.push_back(static_cast<char>(0x80 | ((c >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
    }
}

constexpr char32_t kReplacement = 0xFFFD;

std::string from_latin1(Bytes b)
{
    std::string out;
    for (const unsigned char c : b)
        append_utf8(out, c);
    return out;
}

// UTF-16；開頭有 BOM 時依 BOM，否則依 big_endian。不成對的代理字元改成 U+FFFD。
std::string from_utf16(Bytes b, bool big_endian)
{
    std::size_t pos = 0;
    if (b.size() >= 2) {
        if (b[0] == 0xFF && b[1] == 0xFE) {
            big_endian = false;
            pos = 2;
        } else if (b[0] == 0xFE && b[1] == 0xFF) {
            big_endian = true;
            pos = 2;
        }
    }
    auto unit = [&](std::size_t i) -> char32_t {
        return big_endian ? static_cast<char32_t>((b[i] << 8) | b[i + 1]) : static_cast<char32_t>(b[i] | (b[i + 1] << 8));
    };
    std::string out;
    for (; pos + 1 < b.size(); pos += 2) {
        const char32_t u = unit(pos);
        if (u >= 0xD800 && u <= 0xDBFF) {
            if (pos + 3 < b.size()) {
                const char32_t low = unit(pos + 2);
                if (low >= 0xDC00 && low <= 0xDFFF) {
                    append_utf8(out, 0x10000 + ((u - 0xD800) << 10) + (low - 0xDC00));
                    pos += 2;
                    continue;
                }
            }
            append_utf8(out, kReplacement);
        } else if (u >= 0xDC00 && u <= 0xDFFF) {
            append_utf8(out, kReplacement);
        } else {
            append_utf8(out, u);
        }
    }
    return out;
}

// 驗證 UTF-8，無效的位元組改成 U+FFFD
std::string from_utf8(Bytes b)
{
    std::string out;
    std::size_t i = 0;
    while (i < b.size()) {
        const unsigned char c = b[i];
        int length = 0;
        char32_t cp = 0;
        if (c < 0x80) {
            out.push_back(static_cast<char>(c));
            ++i;
            continue;
        }
        if ((c & 0xE0) == 0xC0) { length = 2; cp = c & 0x1F; }
        else if ((c & 0xF0) == 0xE0) { length = 3; cp = c & 0x0F; }
        else if ((c & 0xF8) == 0xF0) { length = 4; cp = c & 0x07; }
        bool valid = length > 0 && i + static_cast<std::size_t>(length) <= b.size();
        for (int k = 1; valid && k < length; ++k) {
            const unsigned char cc = b[i + static_cast<std::size_t>(k)];
            if ((cc & 0xC0) != 0x80)
                valid = false;
            else
                cp = (cp << 6) | (cc & 0x3F);
        }
        const char32_t minimum = length == 2 ? 0x80 : length == 3 ? 0x800 : 0x10000;
        if (valid && (cp < minimum || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)))
            valid = false;
        if (!valid) {
            append_utf8(out, kReplacement);
            ++i;
            continue;
        }
        append_utf8(out, cp);
        i += static_cast<std::size_t>(length);
    }
    return out;
}

bool valid_encoding(unsigned char encoding) { return encoding <= 3; }
bool is_utf16(unsigned char encoding) { return encoding == 1 || encoding == 2; }

std::string decode(unsigned char encoding, Bytes b)
{
    switch (encoding) {
    case 0: return from_latin1(b);
    case 1: return from_utf16(b, false);  // 沒有 BOM 時依常見寫法視為 little-endian
    case 2: return from_utf16(b, true);
    default: return from_utf8(b);
    }
}

// 從 start 開始找字串結尾（UTF-16 為對齊的 00 00），找不到回傳 npos
std::size_t find_terminator(Bytes b, std::size_t start, unsigned char encoding)
{
    if (is_utf16(encoding)) {
        for (std::size_t i = start; i + 1 < b.size(); i += 2) {
            if (b[i] == 0 && b[i + 1] == 0)
                return i;
        }
        return npos;
    }
    for (std::size_t i = start; i < b.size(); ++i) {
        if (b[i] == 0)
            return i;
    }
    return npos;
}

std::size_t terminator_bytes(unsigned char encoding) { return is_utf16(encoding) ? 2 : 1; }

// 以 NUL 分隔的多個字串；去掉空值（包括結尾的 NUL 造成的空字串）
std::vector<std::string> split_strings(unsigned char encoding, Bytes b)
{
    std::vector<std::string> values;
    std::size_t pos = 0;
    while (pos < b.size()) {
        std::size_t end = find_terminator(b, pos, encoding);
        if (end == npos)
            end = b.size();
        std::string value = decode(encoding, b.subspan(pos, end - pos));
        if (!value.empty())
            values.push_back(std::move(value));
        if (end == b.size())
            break;
        pos = end + terminator_bytes(encoding);
    }
    return values;
}

bool valid_frame_id(Bytes b, std::size_t pos)
{
    for (std::size_t i = 0; i < 4; ++i) {
        const unsigned char c = b[pos + i];
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')))
            return false;
    }
    return true;
}

class FrameParser {
public:
    explicit FrameParser(Tag& tag) : tag_(tag) {}

    void handle(const std::string& id, Bytes data)
    {
        if (data.empty()) {
            note(trf("ID3v2 frame {} is empty and was skipped", id));
            return;
        }
        if (id == "TXXX")
            user_text(data);
        else if (id == "COMM")
            comment(data);
        else if (id == "APIC")
            picture(data);
        else if (id[0] == 'T')
            text(id, data);
        else
            other(id);
    }

    void other(const std::string& id)
    {
        if (std::ranges::find(tag_.other_ids, id) == tag_.other_ids.end())
            tag_.other_ids.push_back(id);
    }

    void note(std::string text) { tag_.notes.push_back(std::move(text)); }

private:
    bool check_encoding(const char* id, unsigned char encoding)
    {
        if (valid_encoding(encoding))
            return true;
        note(trf("ID3v2 frame {0} uses an unknown text encoding ({1}) and was skipped", id, static_cast<int>(encoding)));
        return false;
    }

    void text(const std::string& id, Bytes data)
    {
        if (!check_encoding(id.c_str(), data[0]))
            return;
        tag_.texts.push_back({id, {}, {}, split_strings(data[0], data.subspan(1))});
    }

    void user_text(Bytes data)
    {
        const unsigned char encoding = data[0];
        if (!check_encoding("TXXX", encoding))
            return;
        const std::size_t end = find_terminator(data, 1, encoding);
        if (end == npos) {
            note(std::string(tr("ID3v2 frame TXXX has no terminator after the description and was skipped")));
            return;
        }
        TextFrame frame{"TXXX", decode(encoding, data.subspan(1, end - 1)), {}, {}};
        frame.values = split_strings(encoding, data.subspan(end + terminator_bytes(encoding)));
        tag_.texts.push_back(std::move(frame));
    }

    void comment(Bytes data)
    {
        const unsigned char encoding = data[0];
        if (!check_encoding("COMM", encoding))
            return;
        if (data.size() < 4) {
            note(std::string(tr("ID3v2 frame COMM is too short and was skipped")));
            return;
        }
        const std::size_t end = find_terminator(data, 4, encoding);
        if (end == npos) {
            note(std::string(tr("ID3v2 frame COMM has no terminator after the description and was skipped")));
            return;
        }
        TextFrame frame{"COMM", decode(encoding, data.subspan(4, end - 4)),
                        std::string(reinterpret_cast<const char*>(data.data() + 1), 3), {}};
        frame.values = split_strings(encoding, data.subspan(end + terminator_bytes(encoding)));
        tag_.texts.push_back(std::move(frame));
    }

    void picture(Bytes data)
    {
        const unsigned char encoding = data[0];
        if (!check_encoding("APIC", encoding))
            return;
        const std::size_t mime_end = find_terminator(data, 1, 0);  // MIME 一律為 ISO-8859-1
        if (mime_end == npos || mime_end + 2 > data.size()) {
            note(std::string(tr("ID3v2 frame APIC has no terminator after the MIME type and was skipped")));
            return;
        }
        Picture pic;
        pic.mime = from_latin1(data.subspan(1, mime_end - 1));
        pic.type = data[mime_end + 1];
        const std::size_t desc_start = mime_end + 2;
        const std::size_t desc_end = find_terminator(data, desc_start, encoding);
        if (desc_end == npos) {
            note(std::string(tr("ID3v2 frame APIC has no terminator after the description and was skipped")));
            return;
        }
        pic.description = decode(encoding, data.subspan(desc_start, desc_end - desc_start));
        const std::size_t image = desc_end + terminator_bytes(encoding);
        if (image >= data.size()) {
            note(std::string(tr("ID3v2 frame APIC contains no image data and was skipped")));
            return;
        }
        pic.data.assign(data.begin() + static_cast<std::ptrdiff_t>(image), data.end());
        tag_.pictures.push_back(std::move(pic));
    }

    Tag& tag_;
};

} // namespace

std::size_t declared_size(Bytes header)
{
    if (header.size() < kHeaderBytes || header[0] != 'I' || header[1] != 'D' || header[2] != '3')
        return 0;
    const auto size = syncsafe32(header, 6);
    if (!size)
        return 0;
    const bool footer = header[3] == 4 && (header[5] & 0x10);
    return kHeaderBytes + *size + (footer ? kHeaderBytes : 0);
}

std::expected<Tag, std::string> parse(Bytes bytes)
{
    if (bytes.size() < kHeaderBytes || bytes[0] != 'I' || bytes[1] != 'D' || bytes[2] != '3')
        return std::unexpected(std::string(tr("No ID3v2 header")));
    Tag tag;
    tag.major = bytes[3];
    const unsigned char flags = bytes[5];
    if (tag.major == 2)
        return std::unexpected(std::string(tr("ID3v2.2 is not supported")));
    if ((tag.major != 3 && tag.major != 4) || bytes[4] == 0xFF)
        return std::unexpected(trf("Unsupported ID3v2 version 2.{0}.{1}", tag.major, static_cast<int>(bytes[4])));
    const auto declared = syncsafe32(bytes, 6);
    if (!declared)
        return std::unexpected(std::string(tr("The ID3v2 tag size is not a valid syncsafe integer")));
    if (*declared > kMaxTagBytes)
        return std::unexpected(trf("The ID3v2 tag declares {0} bytes; the limit is {1} bytes", *declared, kMaxTagBytes));
    if (*declared > bytes.size() - kHeaderBytes)
        return std::unexpected(trf("The ID3v2 tag declares {0} bytes but only {1} bytes are available", *declared,
                                   bytes.size() - kHeaderBytes));

    const bool unsync = (flags & 0x80) != 0;
    Bytes raw = bytes.subspan(kHeaderBytes, *declared);
    std::vector<unsigned char> resynced;
    if (tag.major == 3 && unsync) {  // v2.3：整個標籤（標頭之後）一起做 unsynchronisation
        resynced = resync(raw);
        raw = resynced;
    }

    std::size_t pos = 0;
    if (flags & 0x40) {  // extended header：只略過，不使用其中的資料
        if (raw.size() < 4)
            return std::unexpected(std::string(tr("The ID3v2 extended header is truncated")));
        std::size_t skip = 0;
        if (tag.major == 3) {
            skip = std::size_t{4} + be32(raw, 0);  // v2.3：大小不含本身的 4 位元組
        } else {
            const auto size = syncsafe32(raw, 0);  // v2.4：大小含本身，至少 6
            if (!size || *size < 6)
                return std::unexpected(std::string(tr("The ID3v2 extended header size is invalid")));
            skip = *size;
        }
        if (skip > raw.size())
            return std::unexpected(std::string(tr("The ID3v2 extended header is larger than the tag")));
        pos = skip;
    }

    FrameParser frames(tag);
    while (pos + kHeaderBytes <= raw.size()) {
        if (raw[pos] == 0)
            break;  // padding
        if (!valid_frame_id(raw, pos)) {
            frames.note(std::string(tr("Unrecognised data after the ID3v2 frames was ignored")));
            break;
        }
        const std::string id(reinterpret_cast<const char*>(raw.data() + pos), 4);
        std::size_t size = 0;
        if (tag.major == 3) {
            size = be32(raw, pos + 4);
        } else {
            // v2.4 規定 syncsafe；部分軟體（舊版 iTunes）寫成一般整數，最高位元為 1 時依一般整數解讀
            const auto safe = syncsafe32(raw, pos + 4);
            size = safe ? *safe : be32(raw, pos + 4);
        }
        const unsigned char format = raw[pos + 9];
        pos += kHeaderBytes;
        if (size > raw.size() - pos)
            return std::unexpected(trf("ID3v2 frame {0} declares {1} bytes but only {2} bytes remain in the tag", id,
                                       size, raw.size() - pos));
        Bytes data = raw.subspan(pos, size);
        pos += size;

        if (size > kMaxFrameBytes) {
            frames.note(trf("ID3v2 frame {0} is larger than {1} bytes and was skipped", id, kMaxFrameBytes));
            continue;
        }

        bool compressed = false;
        bool encrypted = false;
        bool frame_unsync = false;
        std::size_t extra = 0;
        if (tag.major == 3) {
            compressed = format & 0x80;
            encrypted = format & 0x40;
            if (format & 0x20)
                extra += 1;  // grouping identity
        } else {
            if (format & 0x40)
                extra += 1;  // grouping identity
            compressed = format & 0x08;
            encrypted = format & 0x04;
            if (encrypted)
                extra += 1;  // encryption method
            frame_unsync = (format & 0x02) || unsync;
            if (format & 0x01)
                extra += 4;  // data length indicator
        }
        if (compressed || encrypted) {
            frames.note(trf("ID3v2 frame {} is compressed or encrypted and was skipped", id));
            continue;
        }
        if (extra > data.size()) {
            frames.note(trf("ID3v2 frame {} is truncated and was skipped", id));
            continue;
        }
        data = data.subspan(extra);
        std::vector<unsigned char> frame_resynced;
        if (frame_unsync) {
            frame_resynced = resync(data);
            data = frame_resynced;
        }
        frames.handle(id, data);
    }
    return tag;
}

} // namespace ape::id3v2
