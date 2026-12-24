// <windows.h> qui e non altrove: va in conflitto con JUCE
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <string>

void esConsoleWrite (const char* utf8, bool toStderr)
{
    const DWORD which = toStderr ? STD_ERROR_HANDLE : STD_OUTPUT_HANDLE;
    HANDLE h = GetStdHandle (which);
    if (h == nullptr || h == INVALID_HANDLE_VALUE)   // avviato da un terminale senza reindirizzamento
    {
        if (! AttachConsole (ATTACH_PARENT_PROCESS) && GetLastError() != ERROR_ACCESS_DENIED) return;
        h = CreateFileW (L"CONOUT$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) return;
        SetStdHandle (which, h);
    }
    const std::string line = std::string (utf8) + "\r\n";
    DWORD mode = 0, done = 0;
    if (GetConsoleMode (h, &mode))
    {
        std::wstring wide ((size_t) MultiByteToWideChar (CP_UTF8, 0, line.data(), (int) line.size(), nullptr, 0), L'\0');
        MultiByteToWideChar (CP_UTF8, 0, line.data(), (int) line.size(), wide.data(), (int) wide.size());
        WriteConsoleW (h, wide.data(), (DWORD) wide.size(), &done, nullptr);
    }
    else WriteFile (h, line.data(), (DWORD) line.size(), &done, nullptr);
}
