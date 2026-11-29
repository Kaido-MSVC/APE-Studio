#include "info_controller.h"

#include "win32_dialogs.h"

#include "ape/core.h"
#include "ape/i18n.h"
#include "ape/tag.h"

#include <format>

namespace fs = std::filesystem;
using ape::tr;
using ape::trf;

namespace ape_gui {
namespace {

std::string version_text(int x1000)
{
    if (x1000 <= 0)
        return std::string(tr("Unknown"));
    return std::format("{}.{:02}", x1000 / 1000, (x1000 % 1000) / 10);
}

std::string level_text(int sdk_level)
{
    switch (sdk_level) {
    case 1000: return std::string(tr("Fast"));
    case 2000: return std::string(tr("Normal"));
    case 3000: return std::string(tr("High"));
    case 4000: return std::string(tr("Extra High"));
    case 5000: return std::string(tr("Insane"));
    default: return std::to_string(sdk_level);
    }
}

std::string bytes_text(std::int64_t bytes)
{
    return trf("{0:.1f} MB ({1} bytes)", static_cast<double>(bytes) / (1024.0 * 1024.0), bytes);
}

} // namespace

InfoController::InfoController(Context& context) : ctx_(context)
{
    ctx_.ui->global<Info>().on_open_file([this] {
        if (auto file = pick_file(ctx_.hwnd(), ctx_.settings.last_tag_folder,
                                  {{ape::from_utf8(tr("Monkey's Audio files")), L"*.ape;*.apl"},
                                   {ape::from_utf8(tr("All files")), L"*.*"}}))
            load(*file);
    });
}

void InfoController::refresh_texts()
{
    if (!file_.empty())
        load(file_);
}

void InfoController::load(const fs::path& file)
{
    file_ = file;
    const int generation = ++generation_;
    const auto& info_global = ctx_.ui->global<Info>();
    info_global.set_busy(true);
    info_global.set_error("");
    info_global.set_file(to_ss(ape::path_to_utf8(file)));
    info_global.set_rows(std::make_shared<slint::VectorModel<InfoRow>>());

    ctx_.background.run([this, file, generation] {
        auto info = ape::read_info(file);
        std::optional<ape::TagInfo> tags;
        if (info) {
            if (auto t = ape::read_tags(file))
                tags = std::move(*t);
        }
        post_to_ui([this, generation, info = std::move(info), tags = std::move(tags)] {
            if (generation != generation_)
                return;
            const auto& g = ctx_.ui->global<Info>();
            g.set_busy(false);
            if (!info) {
                g.set_error(to_ss(info.error().message));
                return;
            }
            const auto& i = *info;
            const double ratio = i.wav_total_bytes > 0
                ? 100.0 * static_cast<double>(i.ape_total_bytes) / static_cast<double>(i.wav_total_bytes)
                : 0.0;
            auto rows = std::make_shared<slint::VectorModel<InfoRow>>();
            auto add = [&](std::string_view label, std::string value) {
                rows->push_back(InfoRow{to_ss(label), to_ss(value)});
            };
            add(tr("Format version"), version_text(i.file_version));
            add(tr("Encoder version"), version_text(i.program_version));
            add(tr("Compression level"), level_text(i.compression_level));
            add(tr("Original container"), std::string(i.container));
            add(tr("Sample rate"), trf("{} Hz", i.sample_rate));
            add(tr("Bit depth"), i.floating_point ? trf("{} bit (floating point)", i.bits_per_sample)
                                                  : trf("{} bit", i.bits_per_sample));
            add(tr("Channels"), std::to_string(i.channels));
            add(tr("Length"), trf("{:.3f} s", static_cast<double>(i.length_ms) / 1000.0));
            add(tr("Bitrate"), trf("{} kbps", i.average_bitrate));
            add(tr("Original size"), bytes_text(i.wav_total_bytes));
            add(tr("Compressed size"), bytes_text(i.ape_total_bytes));
            add(tr("Compression ratio"), std::format("{:.2f}%", ratio));
            add(tr("Quick verification"), std::string(i.quick_verify_supported ? tr("Supported") : tr("Not supported (full verification is used)")));
            if (tags) {
                std::string kinds;
                if (tags->has_ape_tag)
                    kinds = "APEv2";
                if (tags->has_id3v1)
                    kinds = kinds.empty() ? std::string("ID3v1") : trf("{0}, {1}", kinds, "ID3v1");
                if (kinds.empty())
                    kinds = tr("None");
                add(tr("Tags"), tags->corrupt ? trf("{0} ({1} fields, damaged)", kinds, tags->fields.size())
                                              : trf("{0} ({1} fields)", kinds, tags->fields.size()));
                for (const auto& f : tags->fields) {
                    if (f.type != ape::FieldType::text || f.name == ape::kCuesheetField)
                        continue;
                    std::string value;
                    for (std::size_t k = 0; k < f.values.size(); ++k)
                        value += (k ? "; " : "") + f.values[k];
                    add(f.name, value);
                }
            }
            g.set_rows(rows);
        });
    });
}

} // namespace ape_gui
