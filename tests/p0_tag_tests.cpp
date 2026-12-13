#include "internal.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <thread>

namespace fs = std::filesystem;

namespace {

bool replaced_after_write_failure = false;
std::jthread close_pending_file;

std::string read_bytes(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

unsigned long unexpected_replace(const fs::path&, const fs::path&, const fs::path&)
{
    replaced_after_write_failure = true;
    return ERROR_INVALID_FUNCTION;
}

std::expected<ape::TagWriteResult, ape::Error> fail_staged_write(const fs::path& staged, const ape::TagEdit& edit)
{
    const auto edited = ape::detail::write_tags_unchecked(staged, edit);
    if (!edited)
        return std::unexpected(edited.error());
    // 模擬暫存副本部分完成後遇到真正的 Win32 寫入失敗。
    HANDLE handle = CreateFileW(staged.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return std::unexpected(ape::make_error(ape::errc::tag_changed));
    DWORD bytes = 0;
    const bool rejected = !WriteFile(handle, "x", 1, &bytes, nullptr) && GetLastError() == ERROR_ACCESS_DENIED;
    const bool closed = CloseHandle(handle);
    return std::unexpected(ape::make_error(rejected && closed ? ape::errc::tag_write : ape::errc::tag_changed));
}

unsigned long move_original_to_backup(const fs::path& target, const fs::path&, const fs::path& backup)
{
    return MoveFileExW(target.c_str(), backup.c_str(), 0) ? ERROR_UNABLE_TO_MOVE_REPLACEMENT_2 : GetLastError();
}

unsigned long block_restore(const fs::path& target, const fs::path& staged, const fs::path& backup)
{
    const auto status = move_original_to_backup(target, staged, backup);
    if (status != ERROR_UNABLE_TO_MOVE_REPLACEMENT_2)
        return status;
    std::ofstream out(target, std::ios::binary);
    out << "new file";
    out.close();
    return out ? ERROR_UNABLE_TO_MOVE_REPLACEMENT_2 : ERROR_WRITE_FAULT;
}

unsigned long replace_with_delayed_cleanup(const fs::path& target, const fs::path& staged, const fs::path& backup)
{
    const auto pending = staged.parent_path() / L"pending-close";
    const HANDLE handle = CreateFileW(pending.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                      nullptr, CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return GetLastError();
    if (!ReplaceFileW(target.c_str(), staged.c_str(), backup.c_str(), 0, nullptr, nullptr)) {
        const auto error = GetLastError();
        CloseHandle(handle);
        return error;
    }
    close_pending_file = std::jthread([handle] {
        Sleep(40);
        CloseHandle(handle);
    });
    return ERROR_SUCCESS;
}

} // namespace

int wmain(int argc, wchar_t** argv)
{
    if (argc != 3)
        return 2;
    const fs::path source = argv[1];
    const fs::path root = argv[2];
    fs::create_directory(root);
    const auto absolute = root / L"pending.ape";
    const std::array paths{absolute, fs::relative(root, fs::current_path()) / L"." / L"PENDING.APE"};
    const ape::OutputPlan plan(paths);
    if (!plan.error(0) || !plan.error(1) || plan.error(0)->code != ape::errc::output_conflict)
        return 1;
    std::cout << "ok    a relative path and its absolute case alias conflict before creation\n";
    const auto original = read_bytes(source);
    if (original.empty())
        return 2;
    const auto target = root / L"target.ape";
    fs::copy_file(source, target);
    ape::TagEdit edit;
    edit.set_text.push_back({"Title", {"P0 edit"}});

    const auto write_failure = ape::detail::write_tags_transaction(target, edit,
        {fail_staged_write, unexpected_replace});
    if (write_failure || write_failure.error().code != ape::errc::tag_write || replaced_after_write_failure ||
        read_bytes(target) != original)
        return 1;
    std::cout << "ok    staged WriteFile denied and source unchanged\n";

    const auto restored = ape::detail::write_tags_transaction(target, edit,
        {ape::detail::write_tags_unchecked, move_original_to_backup});
    if (restored || restored.error().code != ape::errc::tag_write || read_bytes(target) != original ||
        std::distance(fs::directory_iterator(root), fs::directory_iterator()) != 1)
        return 1;
    std::cout << "ok    partial replacement restored original and left no staging data\n";

    const auto delayed_target = root / L"delayed.ape";
    fs::copy_file(source, delayed_target);
    const auto delayed = ape::detail::write_tags_transaction(delayed_target, edit,
        {ape::detail::write_tags_unchecked, replace_with_delayed_cleanup});
    if (close_pending_file.joinable())
        close_pending_file.join();
    if (!delayed || read_bytes(delayed_target) == original ||
        std::distance(fs::directory_iterator(root), fs::directory_iterator()) != 2)
        return 1;
    fs::remove(delayed_target);
    std::cout << "ok    delayed file close allowed staging cleanup after successful tag replacement\n";

    const auto blocked = ape::detail::write_tags_transaction(target, edit,
        {ape::detail::write_tags_unchecked, block_restore});
    if (blocked || blocked.error().code != ape::errc::tag_recovery || read_bytes(target) != "new file")
        return 1;
    for (const auto& entry : fs::directory_iterator(root)) {
        const auto backup = entry.path() / L"original.ape";
        if (entry.is_directory() && read_bytes(backup) == original &&
            blocked.error().message.contains(ape::path_to_utf8(fs::canonical(backup)))) {
            std::cout << "ok    blocked recovery retained byte-identical backup and reported its path\n";
            return 0;
        }
    }
    return 1;
}
