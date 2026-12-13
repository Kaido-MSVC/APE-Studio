#include "queue_controller.h"

#include "win32_dialogs.h"

#include "ape/batch.h"
#include "ape/i18n.h"

#include <algorithm>
#include <cmath>
#include <expected>
#include <memory>
#include <set>
#include <span>

namespace fs = std::filesystem;
using ape::tr;
using ape::trf;

namespace ape_gui {
namespace {

constexpr std::wstring_view kAudioExtensions[] = {L".wav", L".wave", L".rf64", L".aif", L".aiff", L".aifc",
                                                   L".w64", L".snd", L".au", L".caf"};

std::wstring lower(std::wstring text)
{
    CharLowerBuffW(text.data(), static_cast<DWORD>(text.size()));
    return text;
}

bool has_extension(const fs::path& path, std::span<const std::wstring_view> list)
{
    const std::wstring ext = lower(path.extension().native());
    return std::ranges::find(list, std::wstring_view(ext)) != list.end();
}

std::wstring key_for(const fs::path& path)
{
    std::error_code ec;
    const fs::path canonical = fs::weakly_canonical(path, ec);
    return lower((ec ? path : canonical).native());
}

ItemState state_for(ape::Status status)
{
    switch (status) {
    case ape::Status::ok: return ItemState::Done;
    case ape::Status::skipped: return ItemState::Skipped;
    case ape::Status::failed: return ItemState::Failed;
    case ape::Status::invalid: return ItemState::Invalid;
    case ape::Status::cancelled: return ItemState::Cancelled;
    }
    return ItemState::Failed;
}

constexpr ape::CompressionLevel kLevels[] = {ape::CompressionLevel::fast, ape::CompressionLevel::normal,
                                             ape::CompressionLevel::high, ape::CompressionLevel::extra_high,
                                             ape::CompressionLevel::insane};
constexpr ape::OverwritePolicy kPolicies[] = {ape::OverwritePolicy::fail, ape::OverwritePolicy::skip,
                                              ape::OverwritePolicy::rename, ape::OverwritePolicy::overwrite};

// 一次批次的設定快照（背景執行緒只讀這份，不碰 GUI）
struct Options {
    int mode = 0;
    ape::CompressionLevel level = ape::CompressionLevel::normal;
    ape::VerifyMode verify = ape::VerifyMode::full;
    ape::OverwritePolicy policy = ape::OverwritePolicy::fail;
    bool custom_output = false;
    fs::path output_folder;
    int threads = 1;
    int jobs = 1;
    ape::TagImport tag_import = ape::TagImport::convert;
};

// 完成的項目：輸出檔，encode 另附標籤轉換摘要（略過的細節由 CLI 的報告提供）
std::string output_detail(const ape::OpResult& r)
{
    std::string text = ape::path_to_utf8(r.output);
    if (!r.tag_import || r.tag_import->field_count == 0)
        return text;
    const std::string_view source = r.tag_import->source == "id3v2" ? "ID3v2" : "LIST INFO";
    text += r.tag_import->notes.empty()
                ? trf("  ·  {0} tag fields from {1}", r.tag_import->field_count, source)
                : trf("  ·  {0} tag fields from {1}, {2} items skipped", r.tag_import->field_count, source,
                           r.tag_import->notes.size());
    return text;
}

// 輸出檔名規則與 CLI 相同；同資料夾的 convert 加上等級名稱，避免與來源同名
std::expected<fs::path, ape::Error> output_for(const fs::path& input, const fs::path& root, const Options& o)
{
    std::wstring extension = L".ape";
    if (o.mode == 1) {
        const auto info = ape::read_info(input);
        if (!info)
            return std::unexpected(info.error());
        extension = ape::from_utf8(ape::container_extension(info->format_flags));
    }
    std::wstring name = input.stem().native();
    if (o.custom_output) {
        fs::path relative;
        if (!root.empty()) {
            relative = input.parent_path().lexically_relative(root);
            if (relative == L".")
                relative.clear();
        }
        return o.output_folder / relative / (name + extension);
    }
    if (o.mode == 2)
        name += L" (" + ape::from_utf8(ape::compression_level_name(std::to_underlying(o.level))) + L")";
    return input.parent_path() / (name + extension);
}

} // namespace

struct QueueController::Run {
    explicit Run(std::size_t n) : progress(n), state(n), results(n), outputs(n) {}
    std::vector<std::size_t> indices;  // 對應 entries_ 的位置
    std::vector<std::atomic<float>> progress;
    std::vector<std::atomic<int>> state;  // 0 等待、1 執行中、2 完成（results 已寫入）
    std::vector<ape::OpResult> results;
    std::vector<fs::path> outputs;
    std::stop_source stop;
    Options options;
};

QueueController::QueueController(Context& context) :
    ctx_(context), model_(std::make_shared<slint::VectorModel<QueueItem>>())
{
    const auto& q = ctx_.ui->global<Queue>();
    const auto& s = ctx_.settings;
    q.set_mode(static_cast<JobMode>(s.mode));
    q.set_level(s.level);
    q.set_verify_mode(s.verify_mode);
    q.set_custom_output(s.custom_output);
    q.set_output_folder(to_ss(ape::path_to_utf8(s.output_folder)));
    q.set_overwrite(s.overwrite);
    q.set_recursive(s.recursive);
    q.set_items(model_);
    wire();
    refresh_texts();
    update_counts();
}

QueueController::~QueueController()
{
    if (run_)
        run_->stop.request_stop();
    // worker_（jthread）在此 join；之後送到事件迴圈的 finish 不會再執行
}

void QueueController::wire()
{
    const auto& q = ctx_.ui->global<Queue>();

    q.on_add_files([this] {
        const bool encode = ctx_.ui->global<Queue>().get_mode() == JobMode::Encode;
        std::vector<FileFilter> filters;
        if (encode)
            filters.push_back({ape::from_utf8(tr("Audio files")), L"*.wav;*.wave;*.rf64;*.aif;*.aiff;*.aifc;*.w64;*.snd;*.au;*.caf"});
        else
            filters.push_back({ape::from_utf8(tr("Monkey's Audio files")), L"*.ape;*.mac;*.apl"});
        filters.push_back({ape::from_utf8(tr("All files")), L"*.*"});
        auto files = pick_files(ctx_.hwnd(), ctx_.settings.last_input_folder, filters);
        if (!files.empty()) {
            ctx_.settings.last_input_folder = files.front().parent_path();
            ctx_.save();
            add_paths(std::move(files));
        }
    });
    q.on_add_folder([this] {
        if (auto folder = pick_folder(ctx_.hwnd(), ctx_.settings.last_input_folder)) {
            ctx_.settings.last_input_folder = *folder;
            ctx_.save();
            add_paths({*folder});
        }
    });
    q.on_choose_output([this] {
        if (auto folder = pick_folder(ctx_.hwnd(), ctx_.settings.output_folder)) {
            ctx_.ui->global<Queue>().set_output_folder(to_ss(ape::path_to_utf8(*folder)));
            sync_options_from_ui();
        }
    });
    q.on_toggle_select([this](int index) {
        if (running() || index < 0 || static_cast<std::size_t>(index) >= entries_.size())
            return;
        auto& entry = entries_[static_cast<std::size_t>(index)];
        entry.selected = !entry.selected;
        auto row = *model_->row_data(static_cast<std::size_t>(index));
        row.selected = entry.selected;
        model_->set_row_data(static_cast<std::size_t>(index), row);
    });
    q.on_remove_selected([this] {
        if (running())
            return;
        std::erase_if(entries_, [](const Entry& e) { return e.selected; });
        rebuild_model();
    });
    q.on_clear([this] {
        if (running())
            return;
        entries_.clear();
        ctx_.ui->global<Queue>().set_notice("");
        ctx_.ui->global<Queue>().set_finished(false);
        rebuild_model();
    });
    q.on_start([this] { start(); });
    q.on_cancel([this] { cancel(); });
    q.on_open_output([this] {
        if (!last_output_folder_.empty())
            open_folder(last_output_folder_);
    });
    q.on_options_changed([this] { sync_options_from_ui(); });
}

void QueueController::sync_options_from_ui()
{
    const auto& q = ctx_.ui->global<Queue>();
    auto& s = ctx_.settings;
    s.mode = static_cast<int>(q.get_mode());
    s.level = std::clamp(q.get_level(), 0, 4);
    s.verify_mode = std::clamp(q.get_verify_mode(), 0, 1);
    s.custom_output = q.get_custom_output();
    s.output_folder = fs::path(ape::from_utf8(std::string_view(q.get_output_folder())));
    s.overwrite = std::clamp(q.get_overwrite(), 0, 3);
    s.recursive = q.get_recursive();
    ctx_.save();
    refresh_texts();
}

void QueueController::refresh_texts()
{
    const int cpus = ape::logical_processor_count();
    const int threads = std::min(ctx_.settings.threads, cpus);
    const int jobs = ape::plan_parallel_jobs(ctx_.settings.jobs, threads, cpus);
    ctx_.ui->global<Queue>().set_plan(to_ss(trf("{0} files at a time, {1} threads each", jobs, threads)));
}

void QueueController::add_paths(std::vector<fs::path> paths)
{
    if (running() || paths.empty())
        return;
    const bool encode = ctx_.settings.mode == 0;
    const bool recursive = ctx_.ui->global<Queue>().get_recursive();

    // 資料夾掃描可能很久，在背景執行；結果回到 GUI 執行緒再合併與去除重複
    ctx_.background.run([this, paths = std::move(paths), encode, recursive] {
        std::vector<Entry> found;
        int ignored = 0;
        auto matches = [&](const fs::path& path) {
            return encode ? has_extension(path, kAudioExtensions) : ape::sdk_file_kind(path) != ape::SdkFileKind::other;
        };
        for (const auto& path : paths) {
            std::error_code ec;
            if (fs::is_directory(path, ec)) {
                std::vector<fs::path> files;
                auto collect = [&](auto iterator) {
                    for (; !ec && iterator != decltype(iterator){}; iterator.increment(ec)) {
                        std::error_code entry_error;
                        if (iterator->is_regular_file(entry_error) && matches(iterator->path()))
                            files.push_back(iterator->path());
                        else if (entry_error)
                            ++ignored;
                    }
                };
                if (recursive)
                    collect(fs::recursive_directory_iterator(path, fs::directory_options::skip_permission_denied, ec));
                else
                    collect(fs::directory_iterator(path, fs::directory_options::skip_permission_denied, ec));
                if (ec)
                    ++ignored;
                std::ranges::sort(files);
                for (auto& file : files) {
                    Entry entry;
                    entry.key = key_for(file);
                    entry.path = std::move(file);
                    entry.root = path;
                    found.push_back(std::move(entry));
                }
            } else if (fs::is_regular_file(path, ec) &&
                       (has_extension(path, kAudioExtensions) || ape::sdk_file_kind(path) != ape::SdkFileKind::other)) {
                Entry entry;
                entry.path = path;
                entry.key = key_for(path);
                found.push_back(std::move(entry));
            } else {
                ++ignored;
            }
        }
        post_to_ui([this, found = std::move(found), ignored]() mutable { merge_scanned(std::move(found), ignored); });
    });
}

void QueueController::merge_scanned(std::vector<Entry> found, int ignored)
{
    std::set<std::wstring> existing;
    for (const auto& entry : entries_)
        existing.insert(entry.key);
    int added = 0;
    int duplicates = 0;
    for (auto& entry : found) {
        if (!existing.insert(entry.key).second) {
            ++duplicates;
            continue;
        }
        entries_.push_back(std::move(entry));
        ++added;
    }
    rebuild_model();

    std::string notice;
    if (duplicates > 0)
        notice = trf("Skipped {} duplicate items.", duplicates);
    if (ignored > 0)
        notice += (notice.empty() ? "" : " ") + trf("Ignored {} unsupported items.", ignored);
    if (added == 0 && duplicates == 0 && ignored == 0)
        notice = tr("No matching files were found.");
    ctx_.ui->global<Queue>().set_notice(to_ss(notice));
    ctx_.ui->global<Queue>().set_finished(false);
    if (on_entries_added)
        on_entries_added();
}

void QueueController::rebuild_model()
{
    std::vector<QueueItem> rows;
    rows.reserve(entries_.size());
    for (const auto& entry : entries_) {
        QueueItem row;
        row.name = to_ss(ape::path_to_utf8(entry.path.filename()));
        row.folder = to_ss(ape::path_to_utf8(entry.path.parent_path()));
        row.state = entry.state;
        row.progress = entry.progress;
        row.detail = to_ss(entry.detail);
        row.selected = entry.selected;
        rows.push_back(std::move(row));
    }
    model_->clear();
    for (auto& row : rows)
        model_->push_back(std::move(row));
    update_counts();
}

void QueueController::update_counts()
{
    int done = 0;
    int failed = 0;
    for (const auto& entry : entries_) {
        done += entry.state == ItemState::Done || entry.state == ItemState::Skipped;
        failed += entry.state == ItemState::Failed || entry.state == ItemState::Invalid;
    }
    const auto& q = ctx_.ui->global<Queue>();
    q.set_total_count(static_cast<int>(entries_.size()));
    q.set_done_count(done);
    q.set_failed_count(failed);
    if (!running())
        q.set_overall_progress(entries_.empty() ? 0.0f : static_cast<float>(done) / static_cast<float>(entries_.size()));
}

void QueueController::start()
{
    if (running())
        return;
    sync_options_from_ui();
    const auto& s = ctx_.settings;
    const auto& q = ctx_.ui->global<Queue>();
    if (s.mode != 3 && s.custom_output && s.output_folder.empty()) {
        q.set_notice(to_ss(tr("Choose an output folder first.")));
        return;
    }

    std::vector<std::size_t> indices;
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        if (entries_[i].state != ItemState::Done && entries_[i].state != ItemState::Skipped)
            indices.push_back(i);
    }
    if (indices.empty()) {
        q.set_notice(to_ss(tr("Every item in the queue is already done. Clear the queue or add more files.")));
        return;
    }

    auto run = std::make_shared<Run>(indices.size());
    run->indices = indices;
    run->options.mode = s.mode;
    run->options.level = kLevels[s.level];
    run->options.verify = s.verify_mode == 0 ? ape::VerifyMode::quick : ape::VerifyMode::full;
    run->options.policy = kPolicies[s.overwrite];
    run->options.custom_output = s.custom_output;
    run->options.output_folder = s.output_folder;
    const int cpus = ape::logical_processor_count();
    run->options.threads = std::min(s.threads, cpus);
    run->options.tag_import = s.import_tags ? ape::TagImport::convert : ape::TagImport::skip;
    run->options.jobs = ape::plan_parallel_jobs(s.jobs, run->options.threads, cpus);

    std::vector<std::pair<fs::path, fs::path>> inputs;  // 路徑與根資料夾的快照
    for (const auto index : indices) {
        auto& entry = entries_[index];
        entry.state = ItemState::Pending;
        entry.progress = 0;
        entry.detail.clear();
        entry.error_id.clear();
        entry.selected = false;
        inputs.emplace_back(entry.path, entry.root);
    }
    rebuild_model();
    run_ = run;
    q.set_notice("");
    q.set_running(true);
    q.set_cancelling(false);
    q.set_finished(false);
    q.set_overall_progress(0);

    worker_ = std::jthread([this, run, inputs = std::move(inputs)] {
        const auto& o = run->options;
        // 派工前（在背景執行緒）收集整批來源檔的實際身分：輸出指到任何一個來源時一律拒絕
        auto sources = std::make_shared<ape::SourceSet>();
        std::vector<fs::path> outputs(inputs.size());
        std::vector<std::optional<ape::Error>> setup_errors(inputs.size());
        if (o.mode != 3) {
            for (std::size_t j = 0; j < inputs.size() && !run->stop.stop_requested(); ++j) {
                const auto& [input, root] = inputs[j];
                sources->add(input);
                if (auto output = output_for(input, root, o))
                    outputs[j] = std::move(*output);
                else
                    setup_errors[j] = std::move(output.error());
            }
        }
        const ape::OutputPlan output_plan(outputs, sources.get());
        ape::run_batch(inputs.size(), o.jobs, run->stop.get_token(), [&](std::size_t j) {
            run->state[j].store(1);
            ape::RunOptions options{o.threads, run->stop.get_token(),
                                    [&run, j](double f) { run->progress[j].store(static_cast<float>(f)); }, sources, &output_plan};
            const auto& input = inputs[j].first;
            const auto& output = outputs[j];
            ape::OpResult result;
            if (o.mode == 3) {
                result = ape::verify_file(input, o.verify, options);
            } else if (setup_errors[j]) {
                result = {ape::Status::failed, {}, setup_errors[j], {}};
            } else if (const auto& error = output_plan.error(j)) {
                result = {ape::Status::failed, output, error, {}};
            } else if (o.mode == 0) {
                result = ape::encode_file(input, output, o.level, o.policy, options, o.tag_import);
            } else if (o.mode == 1) {
                result = ape::decode_file(input, output, o.policy, options);
            } else {
                result = ape::convert_file(input, output, o.level, o.policy, options);
            }
            run->results[j] = std::move(result);
            run->state[j].store(2);
        });
        post_to_ui([this, run] { finish(run); });
    });

    poll_timer_.start(slint::TimerMode::Repeated, std::chrono::milliseconds(100), [this] { poll(); });
}

void QueueController::cancel()
{
    if (!run_)
        return;
    run_->stop.request_stop();
    ctx_.ui->global<Queue>().set_cancelling(true);
}

void QueueController::poll()
{
    if (!run_)
        return;
    const auto& run = *run_;
    double total = 0;
    for (std::size_t j = 0; j < run.indices.size(); ++j) {
        const std::size_t index = run.indices[j];
        auto& entry = entries_[index];
        const int state = run.state[j].load();
        const float progress = state == 2 ? 1.0f : run.progress[j].load();
        total += progress;
        ItemState shown = state == 0 ? ItemState::Pending : state == 1 ? ItemState::Running : state_for(run.results[j].status);
        if (shown == entry.state && std::abs(progress - entry.progress) < 0.005f)
            continue;
        entry.state = shown;
        entry.progress = progress;
        auto row = *model_->row_data(index);
        row.state = shown;
        row.progress = progress;
        model_->set_row_data(index, row);
    }
    update_counts();
    ctx_.ui->global<Queue>().set_overall_progress(static_cast<float>(total / static_cast<double>(run.indices.size())));
}

void QueueController::finish(std::shared_ptr<Run> run)
{
    if (run != run_)
        return;
    poll_timer_.stop();
    worker_ = {};  // 已結束，join 立即返回

    fs::path first_output;
    bool any_written = false;
    for (std::size_t j = 0; j < run->indices.size(); ++j) {
        auto& entry = entries_[run->indices[j]];
        if (run->state[j].load() != 2) {  // 取消後未開始
            entry.state = ItemState::Cancelled;
            entry.progress = 0;
            entry.detail = tr("Cancelled");
            entry.error_id = "cancelled";
            continue;
        }
        const auto& r = run->results[j];
        entry.state = state_for(r.status);
        entry.progress = r.status == ape::Status::ok ? 1.0f : 0.0f;
        entry.output = r.output;
        entry.error_id = r.error ? r.error->id : "";
        if (r.status == ape::Status::ok && run->options.mode == 3)
            entry.detail = r.verify_mode_used == ape::VerifyMode::quick ? tr("Quick verification passed")
                                                                         : tr("Full verification passed");
        else if (r.status == ape::Status::ok)
            entry.detail = output_detail(r);
        else
            entry.detail = r.error ? r.error->message : "";
        if (r.status == ape::Status::ok && run->options.mode != 3) {
            any_written = true;
            if (first_output.empty())
                first_output = r.output;
        }
    }
    run_.reset();
    last_output_folder_ = run->options.custom_output ? run->options.output_folder : first_output.parent_path();

    const auto& q = ctx_.ui->global<Queue>();
    q.set_running(false);
    q.set_cancelling(false);
    q.set_finished(any_written);
    rebuild_model();

    if (any_written && ctx_.settings.open_output_when_done && !last_output_folder_.empty())
        open_folder(last_output_folder_);
    if (on_batch_finished)
        on_batch_finished();
}

} // namespace ape_gui
