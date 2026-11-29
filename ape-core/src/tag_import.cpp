// WAV／AIFF 內的中繼資料（ID3v2、LIST INFO）轉成 APEv2 欄位（規格 5.5.5）。
// 來源檔只讀取；所有區塊大小都視為不可信資料，先與檔案大小比對再讀取。

#include "ape/i18n.h"
#include "ape/tag.h"
#include "id3v2.h"
#include "internal.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstring>
#include <fstream>
#include <optional>
#include <ranges>
#include <string_view>

namespace fs = std::filesystem;

namespace ape {
namespace {

constexpr std::size_t kMaxListBytes = 1024 * 1024;  // LIST INFO 只有短文字，1 MB 已非常寬裕
constexpr int kMaxChunks = 100000;                    // 防止大量極小區塊造成長時間掃描

// ID3v1 genre 編號（與 SDK Shared/ID3Genres.h 相同的 148 個名稱，ID3v1 匯入結果因此一致）
constexpr std::array<std::string_view, 148> kGenres{
    "Blues", "Classic Rock", "Country", "Dance", "Disco", "Funk", "Grunge", "Hip-Hop",
    "Jazz", "Metal", "New Age", "Oldies", "Other", "Pop", "R&B", "Rap", "Reggae", "Rock", "Techno",
    "Industrial", "Alternative", "Ska", "Death Metal", "Pranks", "Soundtrack", "Euro-Techno", "Ambient",
    "Trip-Hop", "Vocal", "Jazz+Funk", "Fusion", "Trance", "Classical", "Instrumental", "Acid", "House", "Game",
    "Sound Clip", "Gospel", "Noise", "AlternRock", "Bass", "Soul", "Punk", "Space", "Meditative", "Instrumental Pop",
    "Instrumental Rock", "Ethnic", "Gothic", "Darkwave", "Techno-Industrial", "Electronic", "Pop-Folk", "Eurodance",
    "Dream", "Southern Rock", "Comedy", "Cult", "Gangsta", "Top 40", "Christian Rap", "Pop/Funk", "Jungle",
    "Native American", "Cabaret", "New Wave", "Psychedelic", "Rave", "Showtunes", "Trailer", "Lo-Fi", "Tribal",
    "Acid Punk", "Acid Jazz", "Polka", "Retro", "Musical", "Rock & Roll", "Hard Rock", "Folk", "Folk-Rock", "National Folk",
    "Swing", "Fast Fusion", "Bebop", "Latin", "Revival", "Celtic", "Bluegrass", "Avantgarde", "Gothic Rock", "Progressive Rock",
    "Psychedelic Rock", "Symphonic Rock", "Slow Rock", "Big Band", "Chorus", "Easy Listening", "Acoustic", "Humour",
    "Speech", "Chanson", "Opera", "Chamber Music", "Sonata", "Symphony", "Booty Bass", "Primus", "Porn Groove",
    "Satire", "Slow Jam", "Club", "Tango", "Samba", "Folklore", "Ballad", "Power Ballad", "Rhythmic Soul", "Freestyle",
    "Duet", "Punk Rock", "Drum Solo", "Acapella", "Euro-House", "Dance Hall", "Goa", "Drum & Bass", "Club House", "Hardcore",
    "Terror", "Indie", "BritPop", "Black Punk", "Polsk Punk", "Beat", "Christian Gangsta", "Heavy Metal", "Black Metal",
    "Crossover", "Contemporary C", "Christian Rock", "Merengue", "Salsa", "Thrash Metal", "Anime", "JPop", "SynthPop",
};

struct Mapping {
    std::string_view id;
    std::string_view field;
};

// 規格 5.5.5 的對應表（Year 另外依 TDRC → TYER → TORY 的順序取第一個）
constexpr std::array kId3Map{
    Mapping{"TIT2", "Title"},     Mapping{"TPE1", "Artist"},    Mapping{"TPE2", "Album Artist"},
    Mapping{"TALB", "Album"},     Mapping{"TRCK", "Track"},     Mapping{"TCON", "Genre"},
    Mapping{"TPUB", "Publisher"}, Mapping{"TSRC", "ISRC"},
};
constexpr std::array<std::string_view, 3> kYearFrames{"TDRC", "TYER", "TORY"};

constexpr std::array kInfoMap{
    Mapping{"INAM", "Title"}, Mapping{"IART", "Artist"}, Mapping{"IPRD", "Album"},
    Mapping{"ITRK", "Track"}, Mapping{"IPRT", "Track"},  Mapping{"ICRD", "Year"},
    Mapping{"IGNR", "Genre"}, Mapping{"ICMT", "Comment"}, Mapping{"ICOP", "Copyright"},
};

bool iequals(std::string_view a, std::string_view b)
{
    return std::ranges::equal(a, b, [](char x, char y) {
        auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
        return lower(x) == lower(y);
    });
}

std::uint32_t le32(const unsigned char* p)
{
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

std::uint32_t be32(const unsigned char* p)
{
    return (static_cast<std::uint32_t>(p[0]) << 24) | (static_cast<std::uint32_t>(p[1]) << 16) |
           (static_cast<std::uint32_t>(p[2]) << 8) | static_cast<std::uint32_t>(p[3]);
}

std::uint64_t le64(const unsigned char* p)
{
    return static_cast<std::uint64_t>(le32(p)) | (static_cast<std::uint64_t>(le32(p + 4)) << 32);
}

struct Region {
    std::uint64_t offset = 0;
    std::uint64_t size = 0;
};

struct Chunks {
    std::optional<Region> id3;
    std::optional<Region> list_info;
};

class Reader {
public:
    explicit Reader(const fs::path& file) : in_(file, std::ios::binary)
    {
        std::error_code ec;
        size_ = in_ ? fs::file_size(file, ec) : 0;
        if (ec)
            size_ = 0;
    }
    std::uint64_t size() const { return size_; }

    bool read(std::uint64_t offset, std::size_t count, unsigned char* out)
    {
        if (offset > size_ || count > size_ - offset)
            return false;
        in_.clear();
        in_.seekg(static_cast<std::streamoff>(offset));
        in_.read(reinterpret_cast<char*>(out), static_cast<std::streamsize>(count));
        return in_.gcount() == static_cast<std::streamsize>(count);
    }

    std::optional<std::vector<unsigned char>> read(Region region)
    {
        std::vector<unsigned char> buffer(static_cast<std::size_t>(region.size));
        if (!read(region.offset, buffer.size(), buffer.data()))
            return std::nullopt;
        return buffer;
    }

private:
    std::ifstream in_;
    std::uint64_t size_ = 0;
};

// 掃描 RIFF／RF64（little-endian）或 AIFF（big-endian）的區塊，找出 ID3v2 與 LIST INFO
Chunks scan_chunks(Reader& reader, std::vector<std::string>& notes)
{
    Chunks chunks;
    unsigned char header[12];
    if (!reader.read(0, sizeof header, header))
        return chunks;
    const std::string_view form(reinterpret_cast<const char*>(header), 4);
    const std::string_view type(reinterpret_cast<const char*>(header + 8), 4);
    const bool riff = (form == "RIFF" || form == "RF64" || form == "BW64") && type == "WAVE";
    const bool aiff = form == "FORM" && (type == "AIFF" || type == "AIFC");
    if (!riff && !aiff)
        return chunks;  // W64、SND、CAF：不轉換

    std::optional<std::uint64_t> ds64_data_size;
    std::uint64_t offset = 12;
    for (int count = 0; count < kMaxChunks && offset + 8 <= reader.size(); ++count) {
        unsigned char h[8];
        if (!reader.read(offset, sizeof h, h))
            break;
        const std::string id(reinterpret_cast<const char*>(h), 4);
        std::uint64_t size = riff ? le32(h + 4) : be32(h + 4);
        const std::uint64_t body = offset + 8;

        if (riff && id == "ds64" && size >= 16) {
            unsigned char ds64[16];
            if (reader.read(body, sizeof ds64, ds64))
                ds64_data_size = le64(ds64 + 8);
        }
        if (riff && id == "data" && size == 0xFFFFFFFFu && ds64_data_size)
            size = *ds64_data_size;

        const bool fits = size <= reader.size() - body;
        if (id == "id3 " || id == "ID3 ") {
            if (!fits)
                notes.push_back(trf("The {0} chunk declares {1} bytes, which extends past the end of the file; it was not converted", id, size));
            else if (size > id3v2::kMaxTagBytes + 2 * id3v2::kHeaderBytes)
                notes.push_back(trf("The ID3v2 chunk is larger than {} bytes and was not converted", id3v2::kMaxTagBytes));
            else if (!chunks.id3)
                chunks.id3 = Region{body, size};
        } else if (riff && id == "LIST" && size >= 4 && fits) {
            unsigned char list_type[4];
            if (reader.read(body, 4, list_type) && std::memcmp(list_type, "INFO", 4) == 0 && !chunks.list_info) {
                if (size > kMaxListBytes)
                    notes.push_back(trf("The LIST INFO chunk is larger than {} bytes and was not converted", kMaxListBytes));
                else
                    chunks.list_info = Region{body + 4, size - 4};
            }
        }
        if (!fits)
            break;  // 之後的位置無法確定
        offset = body + size + (size & 1);  // 區塊補齊到偶數位元組
    }
    return chunks;
}

// TCON："(13)"、"13" → 對應名稱；"(13)Pop" → "Pop"；"(RX)" → Remix、"(CR)" → Cover
std::string genre_name(std::string value)
{
    auto number = [](std::string_view text) -> std::optional<std::size_t> {
        std::size_t n = 0;
        const auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), n);
        if (ec != std::errc() || ptr != text.data() + text.size() || text.empty())
            return std::nullopt;
        return n;
    };
    if (value.size() >= 3 && value.front() == '(') {
        const auto close = value.find(')');
        if (close != std::string::npos) {
            const std::string_view inside = std::string_view(value).substr(1, close - 1);
            std::string rest = value.substr(close + 1);
            if (!rest.empty())
                return rest;
            if (inside == "RX")
                return "Remix";
            if (inside == "CR")
                return "Cover";
            if (const auto n = number(inside); n && *n < kGenres.size())
                return std::string(kGenres[*n]);
            return value;
        }
    }
    if (const auto n = number(value); n && *n < kGenres.size())
        return std::string(kGenres[*n]);
    return value;
}

std::string mime_extension(std::string mime)
{
    std::ranges::transform(mime, mime.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
    if (mime == "image/jpeg" || mime == "image/jpg" || mime == "jpg")
        return ".jpg";
    if (mime == "image/png" || mime == "png")
        return ".png";
    if (mime == "image/gif")
        return ".gif";
    if (mime == "image/bmp")
        return ".bmp";
    if (mime == "image/webp")
        return ".webp";
    return {};
}

class Builder {
public:
    explicit Builder(ImportedTags& out) : out_(out) {}

    bool has(std::string_view name) const
    {
        return std::ranges::any_of(out_.text, [&](const TagEdit::Text& t) { return iequals(t.name, name); }) ||
               std::ranges::any_of(out_.binary, [&](const TagEdit::Binary& b) { return iequals(b.name, name); });
    }

    // 同名欄位合併為多值
    void add(std::string_view name, const std::vector<std::string>& values)
    {
        if (values.empty())
            return;
        for (auto& t : out_.text) {
            if (iequals(t.name, name)) {
                for (const auto& v : values) {
                    if (std::ranges::find(t.values, v) == t.values.end())
                        t.values.push_back(v);
                }
                return;
            }
        }
        out_.text.push_back({std::string(name), values});
    }

    void add_binary(std::string_view name, std::vector<unsigned char> data)
    {
        out_.binary.push_back({std::string(name), std::move(data)});
    }

private:
    ImportedTags& out_;
};

void convert_id3(const id3v2::Tag& tag, ImportedTags& out)
{
    Builder builder(out);
    auto frames = [&](std::string_view id) {
        return tag.texts | std::views::filter([id](const id3v2::TextFrame& f) { return f.id == id; });
    };

    for (const auto& [id, field] : kId3Map) {
        for (const auto& frame : frames(id)) {
            if (id == "TCON") {
                std::vector<std::string> genres;
                for (const auto& v : frame.values)
                    genres.push_back(genre_name(v));
                builder.add(field, genres);
            } else {
                builder.add(field, frame.values);
            }
        }
    }
    for (const auto id : kYearFrames) {
        if (builder.has("Year"))
            break;
        for (const auto& frame : frames(id))
            builder.add("Year", frame.values);
    }

    // COMM：沒有說明的是一般註解；有說明的（例如 iTunNORM）多半是程式自用資料，不轉換
    for (const auto& frame : frames("COMM")) {
        if (frame.description.empty())
            builder.add("Comment", frame.values);
        else if (!frame.values.empty())
            out.notes.push_back(trf("COMM with description \"{}\" was not converted (only comments without a description become Comment)", frame.description));
    }

    // TXXX → 同名自訂欄位；名稱不符合 APEv2 規則或與上面的標準欄位衝突時略過
    std::vector<std::string> standard_names;
    for (const auto& t : out.text)
        standard_names.push_back(t.name);
    for (const auto& frame : frames("TXXX")) {
        if (frame.values.empty())
            continue;
        if (auto error = validate_field_name(frame.description)) {
            out.notes.push_back(trf("TXXX \"{0}\" was skipped: {1}", frame.description, error->message));
            continue;
        }
        const bool reserved = iequals(frame.description, kCoverFront) || iequals(frame.description, kCoverBack) ||
                              std::ranges::any_of(standard_names, [&](const std::string& n) { return iequals(n, frame.description); });
        if (reserved) {
            out.notes.push_back(trf("TXXX \"{}\" was skipped because the same field already comes from a standard frame", frame.description));
            continue;
        }
        builder.add(frame.description, frame.values);
    }

    // APIC：類型 3 → 封面、4 → 封底；其他類型略過
    for (const auto& pic : tag.pictures) {
        const std::string_view field = pic.type == 3 ? kCoverFront : pic.type == 4 ? kCoverBack : std::string_view();
        if (field.empty()) {
            out.notes.push_back(trf("APIC picture type {0} (\"{1}\", {2} bytes) was skipped; only type 3 (front cover) and 4 (back cover) are converted",
                                    pic.type, pic.description, pic.data.size()));
            continue;
        }
        if (builder.has(field)) {
            out.notes.push_back(trf("An additional APIC picture of type {} was skipped; only the first one is converted", pic.type));
            continue;
        }
        if (pic.mime == "-->") {
            out.notes.push_back(std::string(tr("An APIC picture that only links to an external file was skipped")));
            continue;
        }
        std::string extension = detail::detect_image_extension(pic.data);
        if (extension.empty())
            extension = mime_extension(pic.mime);
        if (extension.empty()) {
            out.notes.push_back(trf("APIC picture type {0} has an unsupported format (MIME \"{1}\") and was skipped", pic.type, pic.mime));
            continue;
        }
        std::vector<unsigned char> value(extension.begin(), extension.end());
        value.push_back(0);
        value.insert(value.end(), pic.data.begin(), pic.data.end());
        builder.add_binary(field, std::move(value));
    }

    // 其他 frame：列出 ID 供參考
    std::vector<std::string> unused = tag.other_ids;
    for (const auto& frame : tag.texts) {
        const bool used = frame.id == "TXXX" || frame.id == "COMM" ||
                          std::ranges::any_of(kId3Map, [&](const Mapping& m) { return m.id == frame.id; }) ||
                          std::ranges::find(kYearFrames, frame.id) != kYearFrames.end();
        if (!used && std::ranges::find(unused, frame.id) == unused.end())
            unused.push_back(frame.id);
    }
    if (!unused.empty()) {
        std::string ids;
        for (const auto& id : unused)
            ids += (ids.empty() ? "" : ", ") + id;
        out.notes.push_back(trf("ID3v2 frames without an APEv2 mapping were not converted: {}", ids));
    }
}

void convert_list_info(const std::vector<unsigned char>& data, ImportedTags& out)
{
    // 先收集所有值，整個區塊一起判斷編碼（規格 5.5.4 的規則：有效 UTF-8 視為 UTF-8，否則 ANSI）
    struct Item {
        std::string id;
        std::string raw;
    };
    std::vector<Item> items;
    std::size_t pos = 0;
    while (pos + 8 <= data.size()) {
        const std::string id(reinterpret_cast<const char*>(&data[pos]), 4);
        const std::uint32_t size = le32(&data[pos + 4]);
        pos += 8;
        if (size > data.size() - pos) {
            out.notes.push_back(trf("LIST INFO item {} extends past the chunk; the remaining items were ignored", id));
            break;
        }
        std::string raw(reinterpret_cast<const char*>(&data[pos]), size);
        while (!raw.empty() && raw.back() == '\0')
            raw.pop_back();
        items.push_back({id, std::move(raw)});
        pos += size + (size & 1);
    }

    std::string joined;
    for (const auto& item : items)
        joined += item.raw;
    const auto probe = detail::decode_text(joined, CueEncoding{});

    Builder builder(out);
    std::vector<std::string> unused;
    for (const auto& item : items) {
        const auto map = std::ranges::find_if(kInfoMap, [&](const Mapping& m) { return m.id == item.id; });
        if (map == kInfoMap.end()) {
            if (std::ranges::find(unused, item.id) == unused.end())
                unused.push_back(item.id);
            continue;
        }
        if (item.raw.empty() || builder.has(map->field))
            continue;
        const auto decoded = detail::decode_text(item.raw, probe.encoding == "utf8" ? CueEncoding{CueEncoding::Kind::utf8, 0}
                                                                                   : CueEncoding{CueEncoding::Kind::ansi, 0});
        if (!decoded.utf8 || decoded.utf8->empty())
            continue;
        builder.add(map->field, {*decoded.utf8});
    }
    if (!out.text.empty())
        out.notes.push_back(trf("LIST INFO text was read as {}", probe.encoding));
    if (!unused.empty()) {
        std::string ids;
        for (const auto& id : unused)
            ids += (ids.empty() ? "" : ", ") + id;
        out.notes.push_back(trf("LIST INFO items without an APEv2 mapping were not converted: {}", ids));
    }
}

} // namespace

ImportedTags read_import_tags(const fs::path& audio)
{
    ImportedTags out;
    Reader reader(audio);
    if (reader.size() == 0)
        return out;
    const Chunks chunks = scan_chunks(reader, out.notes);

    if (chunks.id3) {
        const auto bytes = reader.read(*chunks.id3);
        if (!bytes) {
            out.notes.push_back(std::string(tr("The ID3v2 chunk could not be read")));
        } else if (auto tag = id3v2::parse(*bytes); !tag) {
            out.notes.push_back(trf("The ID3v2 tag is damaged and was not converted: {}", tag.error()));
        } else {
            out.notes.insert(out.notes.end(), tag->notes.begin(), tag->notes.end());
            convert_id3(*tag, out);
            if (out.field_count() > 0) {
                out.source = "id3v2";
                if (chunks.list_info)
                    out.notes.push_back(std::string(tr("LIST INFO was not used because the file has an ID3v2 tag")));
                return out;
            }
        }
    }

    if (chunks.list_info) {
        if (const auto bytes = reader.read(*chunks.list_info)) {
            convert_list_info(*bytes, out);
            if (out.field_count() > 0)
                out.source = "riff_info";
        }
    }
    return out;
}

} // namespace ape
