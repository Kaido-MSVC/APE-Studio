// 測試工具：執行命令，讀到指定行數的標準輸出後送出 CTRL_BREAK_EVENT，
// 模擬使用者在主控台按下 Ctrl+C／Ctrl+Break（CLI 以同一個 SetConsoleCtrlHandler 處理兩者）。
//
// 用法：ctrlbreak <行數> <程式> [參數...]
//   子程序的標準輸出原樣轉印到本程式的標準輸出；結束代碼為子程序的結束代碼。
//   GenerateConsoleCtrlEvent 只能對同一個主控台的程序群組送出 CTRL_BREAK（CTRL_C 無法指定群組），
//   因此子程序以 CREATE_NEW_PROCESS_GROUP 建立。

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstdio>
#include <cwchar>
#include <string>

namespace {

std::wstring quote(const wchar_t* arg)
{
    std::wstring result = L"\"";
    std::size_t slashes = 0;
    for (const wchar_t* p = arg; *p; ++p) {
        if (*p == L'\\') {
            ++slashes;
            continue;
        }
        if (*p == L'"')
            result.append(slashes * 2 + 1, L'\\');
        else
            result.append(slashes, L'\\');
        slashes = 0;
        result += *p;
    }
    result.append(slashes * 2, L'\\');
    result += L'"';
    return result;
}

} // namespace

int wmain(int argc, wchar_t* argv[])
{
    if (argc < 3) {
        std::fwprintf(stderr, L"usage: ctrlbreak <lines> <program> [args...]\n");
        return 2;
    }
    const long lines_before_break = std::wcstol(argv[1], nullptr, 10);

    // 沒有主控台時（例如由服務啟動）建立一個，子程序才能收到主控台事件
    if (GetConsoleWindow() == nullptr)
        AllocConsole();
    // 本程式不處理 CTRL_BREAK（送給子程序群組時，本程式不在該群組，不會收到）

    std::wstring command = quote(argv[2]);
    for (int i = 3; i < argc; ++i)
        command += L" " + quote(argv[i]);

    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE read_end = nullptr;
    HANDLE write_end = nullptr;
    if (!CreatePipe(&read_end, &write_end, &sa, 0))
        return 3;
    SetHandleInformation(read_end, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput = write_end;
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, TRUE, CREATE_NEW_PROCESS_GROUP, nullptr, nullptr,
                        &si, &pi)) {
        std::fwprintf(stderr, L"CreateProcess failed: %lu\n", GetLastError());
        return 3;
    }
    CloseHandle(write_end);

    long seen = 0;
    bool sent = lines_before_break <= 0;
    if (sent)
        GenerateConsoleCtrlEvent(CTRL_BREAK_EVENT, pi.dwProcessId);
    char buffer[4096];
    DWORD got = 0;
    while (ReadFile(read_end, buffer, sizeof(buffer), &got, nullptr) && got > 0) {
        std::fwrite(buffer, 1, got, stdout);
        for (DWORD i = 0; i < got; ++i)
            seen += buffer[i] == '\n';
        if (!sent && seen >= lines_before_break) {
            sent = true;
            if (!GenerateConsoleCtrlEvent(CTRL_BREAK_EVENT, pi.dwProcessId))
                std::fwprintf(stderr, L"GenerateConsoleCtrlEvent failed: %lu\n", GetLastError());
        }
    }
    std::fflush(stdout);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CloseHandle(read_end);
    if (!sent)
        std::fwprintf(stderr, L"ctrlbreak: the program ended before %ld lines\n", lines_before_break);
    return static_cast<int>(code);
}
