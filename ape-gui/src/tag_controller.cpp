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

const ape::TagField* find_field(const ape::TagInfo& info, std::string_view name)
{
    const auto it = std::ranges::find_if(info.fields, [&](const ape::TagField& f) { return iequals(f.name, name); });
    return it == info.fields.end() ? nullptr : &*it;
}

constexpr std::string_view kCueEncodings[] = {"auto", "utf8", "ansi", "cp932", "cp936", "cp949", "cp950"};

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
        if (auto file = pick_file(ctx_.hwnd(), ctx_.settings.last_tag_folder,
                                  input_filters(ape::InputKind::ape_or_apl)))
            load(*file);
    });
    // 畫面的列號經 order_ 對應到 rows_（檔案中的順序）
    t.on_edit_name([this](int index, slint::SharedString text) {
        if (const auto row = row_index(index)) {
            rows_[*row].name = std::string(std::string_view(text));
            update_dirty();
        }
    });
    t.on_edit_value([this](int index, slint::SharedString text) {
        if (const auto row = row_index(index)) {
            rows_[*row].value = std::string(std::string_view(text));
            update_dirty();
        }
    });
    t.on_remove_row([this](int index) {
        if (const auto row = row_index(index)) {
            rows_.erase(rows_.begin() + static_cast<std::ptrdiff_t>(*row));
            order_.erase(order_.begin() + index);
            for (auto& i : order_) {
                if (i > *row)
                    --i;
            }
            push_rows();
            update_dirty();
        }
    });
    t.on_add_row([this] {
        // 新的列放在畫面最後；排序只在載入時進行，編輯中列不會跳動
        rows_.push_back(TagRowState{});
        order_.push_back(rows_.size() - 1);
        push_rows();
        update_dirty();
    });
    t.on_cover_slot_changed([this] { update_cover(); });
    t.on_set_cover([this] {
        if (file_.empty() || ctx_.ui->global<Tags>().get_busy())
            return;
        const std::string field = cover_field();
        // 發起時就記下目前的文件：選檔或讀檔期間改開其他檔案時，結果直接丟棄
        auto ticket = session_.begin("cover:" + lower(field));
        const std::vector<FileFilter> filters{
            {ape::from_utf8(tr("Images")), L"*.jpg;*.jpeg;*.png;*.gif;*.bmp;*.webp"},
            {ape::from_utf8(tr("All files")), L"*.*"}};
        const auto image = pick_file(ctx_.hwnd(), ctx_.settings.last_export_folder, filters);
        if (!image)
            return;
        ctx_.background.run([this, image = *image, field, ticket = std::move(ticket)] {
            auto value = ape::make_cover_value(image);
            post_to_ui([this, value = std::move(value), field, ticket]() mutable {
                if (!session_.accepts(ticket))
                    return;
                if (!value) {
                    set_message(value.error().message, true);
                    return;
                }
                pending_covers_[field] = std::move(*value);
                update_cover();
                update_dirty();
            });
        });
    });
    t.on_remove_cover([this] {
        pending_covers_[cover_field()] = std::nullopt;
        update_cover();
        update_dirty();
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
        ctx_.background.run([this, target = *target, bytes = cover->data, source = file_] {
            ape::SourceSet sources;  // 匯出的目的地不得是正在編輯的 APE／APL
            sources.add(source);
            auto result = ape::write_file(target, bytes, ape::OverwritePolicy::overwrite, &sources);
            post_to_ui([this, result = std::move(result), target] {
                if (result.status == ape::Status::ok)
                    set_message(trf("Exported to {}", ape::path_to_utf8(target)), false);
                else
                    set_message(result.error ? result.error->message : std::string(tr("Export failed")), true);
            });
        });
    });
    t.on_import_cue([this] {
        if (file_.empty() || ctx_.ui->global<Tags>().get_busy())
            return;
        auto ticket = session_.begin("cuesheet");
        const auto cue = pick_file(ctx_.hwnd(), file_.parent_path(),
                                   {{ape::from_utf8(tr("Cue sheets")), L"*.cue"}, {ape::from_utf8(tr("All files")), L"*.*"}});
        if (!cue)
            return;
        const int choice = std::clamp(ctx_.ui->global<Tags>().get_cue_encoding(), 0, 6);
        ctx_.settings.cue_encoding = choice;
        ctx_.save();
        const auto encoding = ape::parse_cue_encoding(kCueEncodings[choice]).value_or(ape::CueEncoding{});
        ctx_.background.run([this, cue = *cue, encoding, ticket = std::move(ticket)] {
            auto text = ape::read_cue_file(cue, encoding);
            post_to_ui([this, text = std::move(text), cue, ticket]() mutable {
                if (!session_.accepts(ticket))
                    return;
                if (!text) {
                    set_message(text.error().message, true);
                    return;
                }
                pending_cuesheet_ = std::optional<std::string>(std::move(text->utf8));
                update_cuesheet_text();
                update_dirty();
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
        ctx_.background.run([this, target = *target, bytes = std::move(bytes), source = file_] {
            ape::SourceSet sources;
            sources.add(source);
            auto result = ape::write_file(target, bytes, ape::OverwritePolicy::overwrite, &sources);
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
        update_dirty();
    });
    t.on_save([this] {
        if (ctx_.ui->global<Queue>().get_running())
            return;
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
            if (is_special_field(row.name)) {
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
        saving_ = true;
        auto ticket = session_.begin("save");
        ctx_.background.run([this, file = file_, edit, ticket = std::move(ticket)] {
            auto result = ape::write_tags(file, edit);
            post_to_ui([this, result = std::move(result), file, ticket] {
                saving_ = false;
                if (!session_.accepts(ticket))
                    return;  // 儲存期間文件已改變（儲存中不允許換檔，正常不會發生）
                ctx_.ui->global<Tags>().set_busy(false);
                if (!result) {
                    set_message(result.error().message, true);
                    return;
                }
                after_load_message_ = result->id3v1_removed
                    ? std::string(tr("Saved. The ID3v1 tag was removed and its fields were merged into APEv2."))
                    : std::string(tr("Saved."));
                load_document(file);
            });
        });
    });
    t.on_revert([this] {
        if (!file_.empty())
            load(file_);
    });
}

bool TagController::can_leave()
{
    if (saving_) {
        set_message(std::string(tr("Wait until the tags have been saved.")), true);
        return false;
    }
    if (!ctx_.ui->global<Tags>().get_dirty())
        return true;
    const auto message = ape::from_utf8(tr("Discard unsaved tag changes?"));
    return MessageBoxW(ctx_.hwnd(), message.c_str(), L"APE Studio",
                       MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) == IDYES;
}

void TagController::load(const fs::path& file)
{
    if (can_leave())
        load_document(file);
}

void TagController::load_document(const fs::path& file)
{
    const std::uint64_t generation = session_.open();
    const auto& t = ctx_.ui->global<Tags>();
    t.set_busy(true);
    t.set_dirty(false);
    t.set_file(to_ss(ape::path_to_utf8(file)));
    ctx_.settings.last_tag_folder = file.parent_path();
    ctx_.save();
    ctx_.background.run([this, file, generation] {
        auto info = ape::read_tags(file);
        const bool blocked = info && ape::check_tag_region(file).has_value();
        // APL 與 3.98 以前的 APE 只能讀取（規格 5.5.1）
        const auto unsupported = info ? ape::check_tag_write_supported(file) : std::nullopt;
        const bool read_only_format = unsupported.has_value();
        const bool read_only_apl = unsupported && unsupported->id == "apl_read_only";
        post_to_ui([this, file, generation, info = std::move(info), blocked, read_only_format, read_only_apl]() mutable {
            if (generation != session_.document())
                return;  // 已改開其他檔案
            ctx_.ui->global<Tags>().set_busy(false);
            if (!info) {
                file_.clear();
                original_ = {};
                pending_covers_.clear();
                pending_cuesheet_ = {};
                rows_.clear();
                order_.clear();
                push_rows();
                ctx_.ui->global<Tags>().set_loaded(false);
                set_message(info.error().message, true);
                return;
            }
            apply_loaded(file, std::move(*info), blocked, read_only_format, read_only_apl);
        });
    });
}

void TagController::apply_loaded(fs::path file, ape::TagInfo info, bool blocked, bool read_only_format,
                                 bool read_only_apl)
{
    file_ = std::move(file);
    original_ = std::move(info);
    pending_covers_.clear();
    pending_cuesheet_.reset();
    rows_ = rows_from_tags(original_);
    order_ = display_order(rows_);

    const auto& t = ctx_.ui->global<Tags>();
    t.set_loaded(true);
    t.set_read_only_format(read_only_format && !blocked);
    t.set_read_only_apl(read_only_apl);
    t.set_blocked(blocked || read_only_format);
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
    for (const auto index : order_) {
        const auto& row = rows_[index];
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
        t.set_cover_preview(false);
        t.set_cover(slint::Image());
        t.set_cover_info(to_ss(pending ? tr("The cover will be removed when you save.")
                                       : file_.empty() ? tr("No file is open.") : tr("No cover art in this slot.")));
        return;
    }
    const auto cover = ape::parse_cover_value(*data);
    if (!cover) {
        t.set_has_cover(false);
        t.set_cover_preview(false);
        t.set_cover_info(to_ss(cover.error().message));
        return;
    }
    // 資料存在就可匯出；預覽在背景解碼完成前（或失敗時）顯示預設圖
    t.set_has_cover(true);
    t.set_cover_preview(false);
    std::string ext = cover->extension.substr(1);
    std::ranges::transform(ext, ext.begin(), [](char c) { return static_cast<char>(std::toupper(static_cast<unsigned char>(c))); });
    const auto kb = (cover->data.size() + 1023) / 1024;
    t.set_cover_info(to_ss(pending ? trf("{0} image, {1} KB, not saved yet", ext, kb) : trf("{0} image, {1} KB", ext, kb)));

    // 解碼在背景執行緒；完成時若仍是同一個欄位才顯示
    const std::uint64_t generation = session_.document();
    ctx_.background.run([this, bytes = cover->data, field, generation] {
        auto image = decode_image(bytes);
        post_to_ui([this, image = std::move(image), field, generation] {
            if (generation != session_.document() || field != cover_field())
                return;
            const auto& tags = ctx_.ui->global<Tags>();
            if (!image)
                return;  // 縮圖失敗或尺寸超過上限：維持預設圖，不配置原始尺寸的緩衝區
            slint::SharedPixelBuffer<slint::Rgba8Pixel> buffer(
                image->width, image->height, reinterpret_cast<const slint::Rgba8Pixel*>(image->pixels.data()));
            tags.set_cover(slint::Image(buffer));
            tags.set_cover_preview(true);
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
    return build_tag_edit(original_, rows_, pending_covers_, pending_cuesheet_, ctx_.settings.keep_id3v1);
}

std::optional<std::size_t> TagController::row_index(int display_index) const
{
    if (display_index < 0 || static_cast<std::size_t>(display_index) >= order_.size())
        return std::nullopt;
    return order_[static_cast<std::size_t>(display_index)];
}

void TagController::update_dirty()
{
    set_dirty(has_changes(original_, rows_, pending_covers_, pending_cuesheet_));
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
