#include "tag_edit.h"

#include <algorithm>
#include <cctype>
#include <set>

namespace ape_gui {
namespace {

bool iequals(std::string_view a, std::string_view b)
{
    return a.size() == b.size() && std::ranges::equal(a, b, [](char x, char y) {
        return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
    });
}

std::string lower(std::string text)
{
    for (auto& c : text)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

const ape::TagField* find_field(const ape::TagInfo& info, std::string_view name)
{
    const auto it = std::ranges::find_if(info.fields, [&](const ape::TagField& f) { return iequals(f.name, name); });
    return it == info.fields.end() ? nullptr : &*it;
}

} // namespace

std::string join_display_values(const std::vector<std::string>& values)
{
    std::string text;
    for (std::size_t i = 0; i < values.size(); ++i)
        text += (i ? "; " : "") + values[i];
    return text;
}

std::vector<std::string> split_display_values(std::string_view text)
{
    std::vector<std::string> values;
    while (true) {
        const auto pos = text.find(';');
        std::string_view part = text.substr(0, pos);
        while (!part.empty() && part.front() == ' ')
            part.remove_prefix(1);
        while (!part.empty() && part.back() == ' ')
            part.remove_suffix(1);
        if (!part.empty())
            values.emplace_back(part);
        if (pos == std::string_view::npos)
            break;
        text.remove_prefix(pos + 1);
    }
    return values;
}

bool is_special_field(std::string_view name)
{
    return iequals(name, ape::kCoverFront) || iequals(name, ape::kCoverBack) || iequals(name, ape::kCuesheetField);
}

std::vector<TagRowState> rows_from_tags(const ape::TagInfo& info)
{
    std::vector<TagRowState> rows;
    for (const auto& field : info.fields) {
        if (is_special_field(field.name))
            continue;
        TagRowState row;
        row.name = row.original_name = field.name;
        row.read_only = field.read_only;
        if (field.type == ape::FieldType::text) {
            row.original_values = field.values;
            row.value = row.original_value = join_display_values(field.values);
        } else {
            row.binary = true;
            row.data_size = field.type == ape::FieldType::external ? field.values.size() : field.data.size();
        }
        rows.push_back(std::move(row));
    }
    return rows;
}

namespace {

constexpr std::string_view kStandardFieldOrder[] = {
    "Title",    "Artist",    "Album",   "Album Artist", "Year",      "Track", "Genre",
    "Disc",     "Composer",  "Conductor", "Comment",    "Publisher", "Copyright", "ISRC",
};

std::size_t standard_rank(std::string_view name)
{
    for (std::size_t i = 0; i < std::size(kStandardFieldOrder); ++i) {
        if (iequals(name, kStandardFieldOrder[i]))
            return i;
    }
    return std::size(kStandardFieldOrder);
}

bool contains_field(const ape::TagInfo& info, std::string_view name)
{
    return find_field(info, name) != nullptr;
}

} // namespace

std::vector<std::size_t> display_order(const std::vector<TagRowState>& rows)
{
    std::vector<std::size_t> order(rows.size());
    for (std::size_t i = 0; i < order.size(); ++i)
        order[i] = i;
    std::ranges::stable_sort(order, [&](std::size_t a, std::size_t b) {
        const auto ra = standard_rank(rows[a].name);
        const auto rb = standard_rank(rows[b].name);
        if (ra != rb)
            return ra < rb;
        if (ra < std::size(kStandardFieldOrder))
            return false;
        return lower(rows[a].name) < lower(rows[b].name);
    });
    return order;
}

bool has_changes(const ape::TagInfo& original, const std::vector<TagRowState>& rows, const PendingCovers& covers,
                 const PendingCuesheet& cuesheet)
{
    // 損毀的標籤存檔時一律整個重寫；判斷「是否有變更」時以一般情況比較
    ape::TagInfo info = original;
    info.corrupt = false;
    const auto edit = build_tag_edit(info, rows, covers, cuesheet, false);
    if (std::ranges::any_of(edit.remove, [&](const std::string& name) { return contains_field(info, name); }))
        return true;
    if (std::ranges::any_of(edit.set_text, [&](const ape::TagEdit::Text& t) {
            return !t.values.empty() || contains_field(info, t.name);
        }))
        return true;
    // 封面：與原本相同的資料不算變更
    return std::ranges::any_of(edit.set_binary, [&](const ape::TagEdit::Binary& b) {
        const auto* f = find_field(info, b.name);
        return f == nullptr || f->data != b.data;
    });
}

ape::TagEdit build_tag_edit(const ape::TagInfo& original, const std::vector<TagRowState>& rows,
                            const PendingCovers& covers, const PendingCuesheet& cuesheet, bool keep_id3v1)
{
    ape::TagEdit edit;
    edit.keep_id3v1 = keep_id3v1;

    // 標籤損毀（但範圍正常）時 ape-core 只允許 clear：整個重寫成畫面上的內容
    edit.clear = original.corrupt;
    std::set<std::string> kept;
    for (const auto& row : rows) {
        if (!row.original_name.empty() && iequals(row.original_name, row.name))
            kept.insert(lower(row.original_name));
    }
    for (const auto& field : original.fields) {
        if (is_special_field(field.name) || field.read_only)
            continue;
        const bool still_here = kept.contains(lower(field.name));
        if (!still_here && !edit.clear)
            edit.remove.push_back(field.name);
        if (still_here && edit.clear && field.type != ape::FieldType::text)
            edit.set_binary.push_back({field.name, field.data});
    }
    for (const auto& row : rows) {
        if (row.binary || row.read_only || row.name.empty())
            continue;
        const bool existing = !row.original_name.empty();
        const bool renamed = !existing || !iequals(row.original_name, row.name);
        const bool edited = !existing || row.value != row.original_value;
        // 沒有編輯過：不送出（clear 時以原始值寫回）。值沒變的改名也沿用原始值，不重新拆分畫面文字。
        if (!renamed && !edited && !edit.clear)
            continue;
        edit.set_text.push_back({row.name, edited ? split_display_values(row.value) : row.original_values});
    }

    for (const auto slot : {ape::kCoverFront, ape::kCoverBack}) {
        const std::string name(slot);
        if (const auto it = covers.find(name); it != covers.end()) {
            if (it->second)
                edit.set_binary.push_back({name, *it->second});
            else if (!edit.clear)
                edit.remove.push_back(name);
        } else if (edit.clear) {
            if (const auto* f = find_field(original, name))
                edit.set_binary.push_back({name, f->data});
        }
    }
    if (cuesheet) {
        if (cuesheet->has_value())
            edit.set_text.push_back({std::string(ape::kCuesheetField), {**cuesheet}});
        else if (!edit.clear)
            edit.remove.emplace_back(ape::kCuesheetField);
    } else if (edit.clear) {
        if (const auto* f = find_field(original, ape::kCuesheetField))
            edit.set_text.push_back({f->name, f->values});
    }
    return edit;
}

} // namespace ape_gui
