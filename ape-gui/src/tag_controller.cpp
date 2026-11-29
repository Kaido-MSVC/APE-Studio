#include "tag_controller.h"

#include "cover_image.h"
#include "win32_dialogs.h"

#include "ape/i18n.h"

#include <algorithm>
#include <set>

namespace fs = std::filesystem;
using ape::tr;
using ape::trf;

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

// 封面與 Cuesheet 由專屬區塊處理，不列在欄位清單
bool is_special(std::string_view name)
{
    return iequals(name, ape::kCoverFront) || iequals(name, ape::kCoverBack) || iequals(name, ape::kCuesheetField);
}

std::vector<std::string> split_values(std::string_view text)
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

const ape::TagField* find_field(const ape::TagInfo& info, std::string_view name)
{
    const auto it = std::ranges::find_if(info.fields, [&](const ape::TagField& f) { return iequals(f.name, name); });
    return it == info.fields.end() ? nullptr : &*it;
}

constexpr std::string_view kCueEncodings[] = {"auto", "utf8", "ansi", "cp932", "cp936", "cp949", "cp950"};

std::vector<FileFilter> ape_filters()
{
    return {{ape::from_utf8(tr("Monkey's Audio files")), L"*.ape;*.apl"}, {ape::from_utf8(tr("All files")), L"*.*"}};
}

} // namespace

TagController::TagController(Context& context) :
    ctx_(context), model_(std::make_shared<slint::VectorModel<TagRow>>())
{
    const auto& t = ctx_.ui->global<Tags>();
    t.set_rows(model_);
    t.set_cue_encoding(ctx_.settings.cue_encoding);
    t.set_keep_id3v1(ctx_.settings.keep_id3v1);
    t.set_cuesheet_info(to_ss(tr("No file is open.")));
    wire();
}

void TagController::wire()
{
    const auto& t = ctx_.ui->global<Tags>();

    t.on_open_file([this] {
        if (auto file = pick_file(ctx_.hwnd(), ctx_.settings.last_tag_folder, ape_filters()))
            load(*file);
    });
    t.on_edit_name([this](int index, slint::SharedString text) {
        if (index >= 0 && static_cast<std::size_t>(index) < rows_.size()) {
            rows_[static_cast<std::size_t>(index)].name = std::string(std::string_view(text));
            set_dirty(true);
        }
    });
    t.on_edit_value([this](int index, slint::SharedString text) {
        if (index >= 0 && static_cast<std::size_t>(index) < rows_.size()) {
            rows_[static_cast<std::size_t>(index)].value = std::string(std::string_view(text));
            set_dirty(true);
        }
    });
    t.on_remove_row([this](int index) {
        if (index >= 0 && static_cast<std::size_t>(index) < rows_.size()) {
            rows_.erase(rows_.begin() + index);
            push_rows();
            set_dirty(true);
        }
    });
    t.on_add_row([this] {
        rows_.push_back(Row{});
        push_rows();
        set_dirty(true);
    });
    t.on_cover_slot_changed([this] { update_cover(); });
    t.on_set_cover([this] {
        const std::vector<FileFilter> filters{
            {ape::from_utf8(tr("Images")), L"*.jpg;*.jpeg;*.png;*.gif;*.bmp;*.webp"},
            {ape::from_utf8(tr("All files")), L"*.*"}};
        const auto image = pick_file(ctx_.hwnd(), ctx_.settings.last_export_folder, filters);
        if (!image)
            return;
        const std::string field = cover_field();
        ctx_.background.run([this, image = *image, field] {
            auto value = ape::make_cover_value(image);
            post_to_ui([this, value = std::move(value), field]() mutable {
                if (!value) {
                    set_message(value.error().message, true);
                    return;
                }
                pending_covers_[field] = std::move(*value);
                update_cover();
                set_dirty(true);
            });
        });
    });
    t.on_remove_cover([this] {
        pending_covers_[cover_field()] = std::nullopt;
        update_cover();
        set_dirty(true);
    });
    t.on_export_cover([this] {
        const std::string field = cover_field();
        const std::vector<unsigned char>* data = nullptr;
        if (const auto it = pending_covers_.find(field); it != pending_covers_.end())
            data = it->second ? &*it->second : nullptr;
        else if (const auto* f = find_field(original_, field))
            data = &f->data;
        if (data == nullptr)
            return;
        const auto cover = ape::parse_cover_value(*data);
        if (!cover) {
            set_message(cover.error().message, true);
            return;
        }
        const std::wstring suffix = iequals(field, ape::kCoverFront) ? L".cover-front" : L".cover-back";
        const auto target = save_file(ctx_.hwnd(), ctx_.settings.last_export_folder,
                                      file_.stem().native() + suffix + ape::from_utf8(cover->extension),
                                      {{ape::from_utf8(tr("Images")), L"*" + ape::from_utf8(cover->extension)}});
        if (!target)
            return;
        ctx_.settings.last_export_folder = target->parent_path();
        ctx_.save();
        ctx_.background.run([this, target = *target, bytes = cover->data] {
            auto result = ape::write_file(target, bytes, ape::OverwritePolicy::overwrite);
            post_to_ui([this, result = std::move(result), target] {
                if (result.status == ape::Status::ok)
                    set_message(trf("Exported to {}", ape::path_to_utf8(target)), false);
                else
                    set_message(result.error ? result.error->message : std::string(tr("Export failed")), true);
            });
        });
    });
    t.on_import_cue([this] {
        const auto cue = pick_file(ctx_.hwnd(), file_.parent_path(),
                                   {{ape::from_utf8(tr("Cue sheets")), L"*.cue"}, {ape::from_utf8(tr("All files")), L"*.*"}});
        if (!cue)
            return;
        const int choice = std::clamp(ctx_.ui->global<Tags>().get_cue_encoding(), 0, 6);
        ctx_.settings.cue_encoding = choice;
        ctx_.save();
        const auto encoding = ape::parse_cue_encoding(kCueEncodings[choice]).value_or(ape::CueEncoding{});
        ctx_.background.run([this, cue = *cue, encoding] {
            auto text = ape::read_cue_file(cue, encoding);
            post_to_ui([this, text = std::move(text), cue]() mutable {
                if (!text) {
                    set_message(text.error().message, true);
                    return;
                }
                pending_cuesheet_ = std::optional<std::string>(std::move(text->utf8));
                update_cuesheet_text();
                set_dirty(true);
                set_message(trf("Imported {0} as {1}. Save to write it to the file.", ape::path_to_utf8(cue.filename()),
                                text->encoding),
                            false);
            });
        });
    });
    t.on_export_cue([this] {
        std::string text;
        if (pending_cuesheet_)
            text = pending_cuesheet_->value_or("");
        else if (const auto* f = find_field(original_, ape::kCuesheetField)) {
            for (std::size_t i = 0; i < f->values.size(); ++i)
                text += (i ? "\r\n" : "") + f->values[i];
        }
        if (text.empty())
            return;
        const auto target = save_file(ctx_.hwnd(), file_.parent_path(), file_.stem().native() + L".cue",
                                      {{ape::from_utf8(tr("Cue sheets")), L"*.cue"}});
        if (!target)
            return;
        std::vector<unsigned char> bytes{0xEF, 0xBB, 0xBF};  // 一律 UTF-8 含 BOM（規格 5.5.4）
        bytes.insert(bytes.end(), text.begin(), text.end());
        ctx_.background.run([this, target = *target, bytes = std::move(bytes)] {
            auto result = ape::write_file(target, bytes, ape::OverwritePolicy::overwrite);
            post_to_ui([this, result = std::move(result), target] {
                if (result.status == ape::Status::ok)
                    set_message(trf("Exported to {}", ape::path_to_utf8(target)), false);
                else
                    set_message(result.error ? result.error->message : std::string(tr("Export failed")), true);
            });
        });
    });
    t.on_remove_cue([this] {
        pending_cuesheet_.emplace(std::nullopt);
        update_cuesheet_text();
        set_dirty(true);
    });
    t.on_save([this] {
        // 欄位名稱檢查在 GUI 執行緒先做（很快），寫入在背景
        std::set<std::string> names;
        for (const auto& row : rows_) {
            if (row.name.empty() && !row.value.empty()) {
                set_message(std::string(tr("Every field needs a name.")), true);
                return;
            }
            if (row.name.empty())
                continue;
            if (auto error = ape::validate_field_name(row.name)) {
                set_message(error->message, true);
                return;
            }
            if (is_special(row.name)) {
                set_message(trf("\"{}\" is managed in the cover art or cue sheet section.", row.name), true);
                return;
            }
            if (!names.insert(lower(row.name)).second) {
                set_message(trf("The field \"{}\" appears more than once.", row.name), true);
                return;
            }
        }
        ctx_.settings.keep_id3v1 = ctx_.ui->global<Tags>().get_keep_id3v1();
        ctx_.save();
        const ape::TagEdit edit = build_edit();
        ctx_.ui->global<Tags>().set_busy(true);
        ctx_.background.run([this, file = file_, edit] {
            auto result = ape::write_tags(file, edit);
            post_to_ui([this, result = std::move(result), file] {
                ctx_.ui->global<Tags>().set_busy(false);
                if (!result) {
                    set_message(result.error().message, true);
                    return;
                }
                after_load_message_ = result->id3v1_removed
                    ? std::string(tr("Saved. The ID3v1 tag was removed and its fields were merged into APEv2."))
                    : std::string(tr("Saved."));
                load(file);
            });
        });
    });
    t.on_revert([this] {
        if (!file_.empty())
            load(file_);
    });
}

void TagController::load(const fs::path& file)
{
    const int generation = ++load_generation_;
    const auto& t = ctx_.ui->global<Tags>();
    t.set_busy(true);
    t.set_file(to_ss(ape::path_to_utf8(file)));
    ctx_.settings.last_tag_folder = file.parent_path();
    ctx_.save();
    ctx_.background.run([this, file, generation] {
        auto info = ape::read_tags(file);
        const bool blocked = info && ape::check_tag_region(file).has_value();
        post_to_ui([this, file, generation, info = std::move(info), blocked]() mutable {
            if (generation != load_generation_)
                return;  // 已改開其他檔案
            ctx_.ui->global<Tags>().set_busy(false);
            if (!info) {
                file_.clear();
                original_ = {};
                rows_.clear();
                push_rows();
                ctx_.ui->global<Tags>().set_loaded(false);
                set_message(info.error().message, true);
                return;
            }
            apply_loaded(file, std::move(*info), blocked);
        });
    });
}

void TagController::apply_loaded(fs::path file, ape::TagInfo info, bool blocked)
{
    file_ = std::move(file);
    original_ = std::move(info);
    pending_covers_.clear();
    pending_cuesheet_.reset();
    rows_.clear();
    for (const auto& field : original_.fields) {
        if (is_special(field.name))
            continue;
        Row row;
        row.name = row.original_name = field.name;
        row.read_only = field.read_only;
        if (field.type == ape::FieldType::text) {
            for (std::size_t i = 0; i < field.values.size(); ++i)
                row.value += (i ? "; " : "") + field.values[i];
        } else {
            row.binary = true;
            row.data_size = field.type == ape::FieldType::external ? field.values.size() : field.data.size();
        }
        rows_.push_back(std::move(row));
    }

    const auto& t = ctx_.ui->global<Tags>();
    t.set_loaded(true);
    t.set_blocked(blocked);
    t.set_corrupt(original_.corrupt);
    t.set_has_id3v1(original_.has_id3v1);
    push_rows();
    update_cover();
    update_cuesheet_text();
    set_dirty(false);
    set_message(std::exchange(after_load_message_, {}), false);
}

void TagController::push_rows()
{
    model_->clear();
    for (const auto& row : rows_) {
        TagRow item;
        item.name = to_ss(row.name);
        item.value = to_ss(row.value);
        item.binary = row.binary;
        item.info = row.binary ? to_ss(trf("Binary data, {} bytes", row.data_size)) : slint::SharedString();
        item.read_only = row.read_only;
        model_->push_back(item);
    }
}

std::string TagController::cover_field() const
{
    return std::string(ctx_.ui->global<Tags>().get_cover_slot() == 1 ? ape::kCoverBack : ape::kCoverFront);
}

void TagController::update_cover()
{
    const auto& t = ctx_.ui->global<Tags>();
    const std::string field = cover_field();
    std::optional<std::vector<unsigned char>> data;
    bool pending = false;
    if (const auto it = pending_covers_.find(field); it != pending_covers_.end()) {
        data = it->second;
        pending = true;
    } else if (const auto* f = find_field(original_, field)) {
        data = f->data;
    }

    if (!data) {
        t.set_has_cover(false);
        t.set_cover(slint::Image());
        t.set_cover_info(to_ss(pending ? tr("The cover will be removed when you save.")
                                       : file_.empty() ? tr("No file is open.") : tr("No cover art in this slot.")));
        return;
    }
    const auto cover = ape::parse_cover_value(*data);
    if (!cover) {
        t.set_has_cover(false);
        t.set_cover_info(to_ss(cover.error().message));
        return;
    }
    std::string ext = cover->extension.substr(1);
    std::ranges::transform(ext, ext.begin(), [](char c) { return static_cast<char>(std::toupper(static_cast<unsigned char>(c))); });
    const auto kb = (cover->data.size() + 1023) / 1024;
    t.set_cover_info(to_ss(pending ? trf("{0} image, {1} KB, not saved yet", ext, kb) : trf("{0} image, {1} KB", ext, kb)));

    // 解碼在背景執行緒；完成時若仍是同一個欄位才顯示
    const int generation = load_generation_;
    ctx_.background.run([this, bytes = cover->data, field, generation] {
        auto image = decode_image(bytes);
        post_to_ui([this, image = std::move(image), field, generation] {
            if (generation != load_generation_ || field != cover_field())
                return;
            const auto& tags = ctx_.ui->global<Tags>();
            if (!image) {
                tags.set_has_cover(false);
                return;
            }
            slint::SharedPixelBuffer<slint::Rgba8Pixel> buffer(
                image->width, image->height, reinterpret_cast<const slint::Rgba8Pixel*>(image->pixels.data()));
            tags.set_cover(slint::Image(buffer));
            tags.set_has_cover(true);
        });
    });
}

void TagController::update_cuesheet_text()
{
    const auto& t = ctx_.ui->global<Tags>();
    std::string text;
    bool removed = false;
    if (pending_cuesheet_) {
        removed = !pending_cuesheet_->has_value();
        text = pending_cuesheet_->value_or("");
    } else if (const auto* f = find_field(original_, ape::kCuesheetField)) {
        for (std::size_t i = 0; i < f->values.size(); ++i)
            text += (i ? "\r\n" : "") + f->values[i];
    }
    t.set_has_cuesheet(!text.empty());
    if (file_.empty())
        t.set_cuesheet_info(to_ss(tr("No file is open.")));
    else if (removed)
        t.set_cuesheet_info(to_ss(tr("The cue sheet will be removed when you save.")));
    else if (text.empty())
        t.set_cuesheet_info(to_ss(tr("This file has no cue sheet.")));
    else {
        const auto lines = std::ranges::count(text, '\n') + (text.back() == '\n' ? 0 : 1);
        t.set_cuesheet_info(to_ss(pending_cuesheet_ ? trf("{0} lines, {1} bytes, not saved yet", lines, text.size())
                                                     : trf("{0} lines, {1} bytes", lines, text.size())));
    }
}

ape::TagEdit TagController::build_edit() const
{
    ape::TagEdit edit;
    edit.keep_id3v1 = ctx_.settings.keep_id3v1;

    // 標籤損毀（但範圍正常）時 ape-core 只允許 clear：整個重寫成畫面上的內容
    edit.clear = original_.corrupt;
    std::set<std::string> kept;
    for (const auto& row : rows_) {
        if (!row.original_name.empty() && iequals(row.original_name, row.name))
            kept.insert(lower(row.original_name));
    }
    for (const auto& field : original_.fields) {
        if (is_special(field.name) || field.read_only)
            continue;
        const bool still_here = kept.contains(lower(field.name));
        if (!still_here && !edit.clear)
            edit.remove.push_back(field.name);
        if (still_here && edit.clear && field.type != ape::FieldType::text)
            edit.set_binary.push_back({field.name, field.data});
    }
    for (const auto& row : rows_) {
        if (row.binary || row.read_only || row.name.empty())
            continue;
        edit.set_text.push_back({row.name, split_values(row.value)});
    }

    for (const auto slot : {ape::kCoverFront, ape::kCoverBack}) {
        const std::string name(slot);
        if (const auto it = pending_covers_.find(name); it != pending_covers_.end()) {
            if (it->second)
                edit.set_binary.push_back({name, *it->second});
            else if (!edit.clear)
                edit.remove.push_back(name);
        } else if (edit.clear) {
            if (const auto* f = find_field(original_, name))
                edit.set_binary.push_back({name, f->data});
        }
    }
    if (pending_cuesheet_) {
        if (pending_cuesheet_->has_value())
            edit.set_text.push_back({std::string(ape::kCuesheetField), {**pending_cuesheet_}});
        else if (!edit.clear)
            edit.remove.emplace_back(ape::kCuesheetField);
    } else if (edit.clear) {
        if (const auto* f = find_field(original_, ape::kCuesheetField))
            edit.set_text.push_back({f->name, f->values});
    }
    return edit;
}

void TagController::set_dirty(bool dirty)
{
    ctx_.ui->global<Tags>().set_dirty(dirty);
    if (dirty)
        ctx_.ui->global<Tags>().set_message("");
}

void TagController::set_message(std::string text, bool error)
{
    ctx_.ui->global<Tags>().set_message(to_ss(text));
    ctx_.ui->global<Tags>().set_message_is_error(error);
}

void TagController::refresh_texts()
{
    push_rows();
    update_cover();
    update_cuesheet_text();
}

} // namespace ape_gui
