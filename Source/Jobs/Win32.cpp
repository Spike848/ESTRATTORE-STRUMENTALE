#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <shellapi.h>
#include <shlobj_core.h>
#include <winhttp.h>
#include "Win32.h"
#include <memory>

#pragma comment (lib, "bcrypt.lib")
#pragma comment (lib, "ole32.lib")
#pragma comment (lib, "shell32.lib")
#pragma comment (lib, "winhttp.lib")

namespace es::win32
{

struct HandleCloser { void operator() (HANDLE h) const { if (h != nullptr && h != INVALID_HANDLE_VALUE) CloseHandle (h); } };
using Handle = std::unique_ptr<void, HandleCloser>;

bool replaceFile (const std::wstring& target, const std::wstring& replacement, const std::wstring& backup)
{
    if (ReplaceFileW (target.c_str(), replacement.c_str(), backup.empty() ? nullptr : backup.c_str(),
                      REPLACEFILE_IGNORE_MERGE_ERRORS | REPLACEFILE_IGNORE_ACL_ERRORS, nullptr, nullptr))
        return true;
    // il file di destinazione non c'e' ancora (prima volta, o interrotto a meta' della sostituzione)
    if (GetLastError() != ERROR_FILE_NOT_FOUND && GetFileAttributesW (target.c_str()) != INVALID_FILE_ATTRIBUTES) return false;
    return MoveFileExW (replacement.c_str(), target.c_str(), MOVEFILE_WRITE_THROUGH) != 0;
}

/** Durante l'operazione Windows dice se il file puo' davvero andare nel Cestino: se no, si annulla. */
struct RecycleOnly : IFileOperationProgressSink
{
    bool recycled = false;
    HRESULT STDMETHODCALLTYPE QueryInterface (REFIID id, void** out) override
    {
        *out = id == IID_IUnknown || id == __uuidof (IFileOperationProgressSink) ? this : nullptr;
        return *out != nullptr ? S_OK : E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override  { return 2; }   // vive sulla pila, piu' a lungo dell'operazione
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE PreDeleteItem (DWORD flags, IShellItem*) override { return (flags & TSF_DELETE_RECYCLE_IF_POSSIBLE) != 0 ? S_OK : E_ABORT; }
    HRESULT STDMETHODCALLTYPE PostDeleteItem (DWORD, IShellItem*, HRESULT result, IShellItem* inBin) override
    {
        recycled = SUCCEEDED (result) && inBin != nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE StartOperations() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE FinishOperations (HRESULT) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PreRenameItem (DWORD, IShellItem*, LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PostRenameItem (DWORD, IShellItem*, LPCWSTR, HRESULT, IShellItem*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PreMoveItem (DWORD, IShellItem*, IShellItem*, LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PostMoveItem (DWORD, IShellItem*, IShellItem*, LPCWSTR, HRESULT, IShellItem*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PreCopyItem (DWORD, IShellItem*, IShellItem*, LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PostCopyItem (DWORD, IShellItem*, IShellItem*, LPCWSTR, HRESULT, IShellItem*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PreNewItem (DWORD, IShellItem*, LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PostNewItem (DWORD, IShellItem*, LPCWSTR, LPCWSTR, DWORD, HRESULT, IShellItem*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE UpdateProgress (UINT, UINT) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE ResetTimer() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PauseTimer() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE ResumeTimer() override { return S_OK; }
};

bool moveToRecycleBin (const std::wstring& path)
{
    const bool initialised = SUCCEEDED (CoInitializeEx (nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE));
    RecycleOnly sink;
    IFileOperation* operation = nullptr;
    IShellItem* item = nullptr;
    if (SUCCEEDED (CoCreateInstance (CLSID_FileOperation, nullptr, CLSCTX_ALL, IID_PPV_ARGS (&operation)))
        && SUCCEEDED (operation->SetOperationFlags (FOF_NO_UI | FOFX_ADDUNDORECORD | FOFX_RECYCLEONDELETE))
        && SUCCEEDED (SHCreateItemFromParsingName (path.c_str(), nullptr, IID_PPV_ARGS (&item)))
        && SUCCEEDED (operation->DeleteItem (item, &sink)))
        operation->PerformOperations();
    if (item != nullptr) item->Release();
    if (operation != nullptr) operation->Release();
    if (initialised) CoUninitialize();
    return sink.recycled;
}

std::string sha256 (const std::wstring& path)
{
    const Handle file (CreateFileW (path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
    if (file.get() == INVALID_HANDLE_VALUE) return {};
    BCRYPT_HASH_HANDLE hash = nullptr;
    if (BCryptCreateHash (BCRYPT_SHA256_ALG_HANDLE, &hash, nullptr, 0, nullptr, 0, 0) != 0) return {};
    std::vector<UCHAR> buffer (1 << 16);
    bool ok = true;
    for (;;)
    {
        DWORD got = 0;
        ok = ReadFile (file.get(), buffer.data(), (DWORD) buffer.size(), &got, nullptr) && BCryptHashData (hash, buffer.data(), got, 0) == 0;
        if (! ok || got == 0) break;
    }
    UCHAR digest[32] {};
    ok = ok && BCryptFinishHash (hash, digest, sizeof (digest), 0) == 0;
    BCryptDestroyHash (hash);
    if (! ok) return {};
    std::string hex;
    for (auto b : digest) { hex += "0123456789abcdef"[b >> 4]; hex += "0123456789abcdef"[b & 15]; }
    return hex;
}

std::wstring joinArguments (const std::vector<std::wstring>& arguments)
{
    std::wstring line;
    for (const auto& a : arguments)
    {
        if (! line.empty()) line += L' ';
        line += L'"';
        size_t slashes = 0;
        for (const auto c : a)
        {
            if (c == L'\\') { ++slashes; continue; }
            line.append (c == L'"' ? slashes * 2 + 1 : slashes, L'\\');   // le barre contano solo prima delle virgolette
            slashes = 0;
            line += c;
        }
        line.append (slashes * 2, L'\\');
        line += L'"';
    }
    return line;
}

std::vector<std::wstring> splitArguments (const std::wstring& commandLine)
{
    int count = 0;
    std::vector<std::wstring> result;
    if (auto** list = CommandLineToArgvW (commandLine.c_str(), &count))
    {
        result.assign (list, list + count);
        LocalFree (list);
    }
    return result;
}

ProcessResult runProcess (const std::wstring& exe, const std::vector<std::wstring>& arguments, const std::wstring& workingDir,
                          const std::function<void (const std::string&)>& onLine,
                          const std::function<bool()>& shouldStop, uint32_t silenceLimitMs)
{
    ProcessResult result;
    SECURITY_ATTRIBUTES inherit { sizeof (inherit), nullptr, TRUE };
    HANDLE r = nullptr, w = nullptr;
    if (! CreatePipe (&r, &w, &inherit, 1 << 16)) return result;
    const Handle readEnd (r);
    Handle writeEnd (w);
    SetHandleInformation (r, HANDLE_FLAG_INHERIT, 0);
    const Handle nul (CreateFileW (L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit, OPEN_EXISTING, 0, nullptr));
    if (nul.get() == INVALID_HANDLE_VALUE) return result;

    const Handle job (CreateJobObjectW (nullptr, nullptr));
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits {};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (job == nullptr || ! SetInformationJobObject (job.get(), JobObjectExtendedLimitInformation, &limits, sizeof (limits))) return result;

    // il figlio eredita solo questi due handle, non tutto cio' che l'app ha aperto
    HANDLE inherited[] { w, nul.get() };
    SIZE_T size = 0;
    InitializeProcThreadAttributeList (nullptr, 1, 0, &size);
    std::vector<char> attributeMemory (size);
    auto* attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST> (attributeMemory.data());
    if (! InitializeProcThreadAttributeList (attributes, 1, 0, &size)) return result;
    UpdateProcThreadAttribute (attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherited, sizeof (inherited), nullptr, nullptr);

    STARTUPINFOEXW startup {};
    startup.StartupInfo.cb = sizeof (startup);
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdInput = nul.get();
    startup.StartupInfo.hStdOutput = startup.StartupInfo.hStdError = w;
    startup.lpAttributeList = attributes;

    std::vector<std::wstring> all { exe };
    all.insert (all.end(), arguments.begin(), arguments.end());
    auto line = joinArguments (all);
    PROCESS_INFORMATION info {};
    const auto created = CreateProcessW (exe.c_str(), line.data(), nullptr, nullptr, TRUE,
                                         CREATE_NO_WINDOW | CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT,
                                         nullptr, workingDir.empty() ? nullptr : workingDir.c_str(), &startup.StartupInfo, &info);
    DeleteProcThreadAttributeList (attributes);
    writeEnd.reset();
    if (! created) return result;
    const Handle process (info.hProcess), thread (info.hThread);
    if (! AssignProcessToJobObject (job.get(), process.get()))
    {
        TerminateProcess (process.get(), 1);
        return result;
    }
    ResumeThread (thread.get());
    result.started = true;

    // aspetta anche i nipoti (yt-dlp.exe avvia una copia di se stesso): dopo, i file a meta' si possono cancellare
    const auto killAll = [&job]
    {
        TerminateJobObject (job.get(), 1);
        for (int i = 0; i < 250; ++i)
        {
            JOBOBJECT_BASIC_ACCOUNTING_INFORMATION count {};
            if (! QueryInformationJobObject (job.get(), JobObjectBasicAccountingInformation, &count, sizeof (count), nullptr)
                || count.ActiveProcesses == 0) break;
            Sleep (20);
        }
    };

    std::string pending;
    auto lastOutput = GetTickCount64();
    const auto drain = [&]
    {
        for (DWORD available = 0; PeekNamedPipe (readEnd.get(), nullptr, 0, nullptr, &available, nullptr) && available > 0;)
        {
            char buffer[4096];
            DWORD got = 0;
            if (! ReadFile (readEnd.get(), buffer, sizeof (buffer), &got, nullptr) || got == 0) break;
            lastOutput = GetTickCount64();
            for (DWORD i = 0; i < got; ++i)
            {
                if (buffer[i] != '\n' && buffer[i] != '\r') pending += buffer[i];
                else if (! pending.empty()) { onLine (pending); pending.clear(); }
            }
            if (shouldStop()) break;
        }
    };
    for (;;)
    {
        const bool ended = WaitForSingleObject (process.get(), 40) == WAIT_OBJECT_0;
        drain();
        if (ended) break;
        result.stopped = shouldStop();
        result.silent = ! result.stopped && GetTickCount64() - lastOutput > silenceLimitMs;
        if (result.stopped || result.silent)
        {
            killAll();
            return result;
        }
    }
    if (! pending.empty()) onLine (pending);
    DWORD code = 1;
    GetExitCodeProcess (process.get(), &code);
    result.exitCode = (int) code;
    killAll();
    return result;
}

struct InternetCloser { void operator() (HINTERNET h) const { if (h != nullptr) WinHttpCloseHandle (h); } };
using Internet = std::unique_ptr<void, InternetCloser>;

HttpResult httpsGet (const std::wstring& url, uint64_t maxBytes,
                     const std::function<bool (const char*, size_t)>& onData,
                     const std::function<void (uint64_t, uint64_t)>& onProgress,
                     const std::function<bool()>& shouldStop)
{
    URL_COMPONENTS parts {};
    parts.dwStructSize = sizeof (parts);
    parts.dwHostNameLength = parts.dwUrlPathLength = parts.dwExtraInfoLength = (DWORD) -1;
    if (! WinHttpCrackUrl (url.c_str(), 0, 0, &parts) || parts.nScheme != INTERNET_SCHEME_HTTPS) return HttpResult::badStatus;
    const std::wstring host (parts.lpszHostName, parts.dwHostNameLength);
    const std::wstring path (parts.lpszUrlPath, parts.dwUrlPathLength + parts.dwExtraInfoLength);

    const Internet session (WinHttpOpen (L"downloader/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0));
    if (session == nullptr) return HttpResult::noConnection;
    WinHttpSetTimeouts (session.get(), 10000, 10000, 10000, 10000);
    DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    WinHttpSetOption (session.get(), WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof (policy));
    const Internet connection (WinHttpConnect (session.get(), host.c_str(), parts.nPort, 0));
    if (connection == nullptr) return HttpResult::noConnection;
    const Internet request (WinHttpOpenRequest (connection.get(), L"GET", path.c_str(), nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE));
    if (request == nullptr
        || ! WinHttpSendRequest (request.get(), nullptr, 0, nullptr, 0, 0, 0)
        || ! WinHttpReceiveResponse (request.get(), nullptr))
        return shouldStop() ? HttpResult::stopped : HttpResult::noConnection;

    DWORD status = 0, statusSize = sizeof (status);
    WinHttpQueryHeaders (request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &statusSize, nullptr);
    if (status != 200) return HttpResult::badStatus;
    uint64_t total = 0;
    DWORD totalSize = sizeof (total);
    if (! WinHttpQueryHeaders (request.get(), WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER64, nullptr, &total, &totalSize, nullptr)) total = 0;
    if (total > maxBytes) return HttpResult::tooLarge;

    std::vector<char> buffer (1 << 16);
    for (uint64_t done = 0;;)
    {
        if (shouldStop()) return HttpResult::stopped;
        DWORD got = 0;
        if (! WinHttpReadData (request.get(), buffer.data(), (DWORD) buffer.size(), &got)) return HttpResult::noConnection;
        if (got == 0) return total != 0 && done != total ? HttpResult::noConnection : HttpResult::ok;
        done += got;
        if (done > maxBytes) return HttpResult::tooLarge;
        if (! onData (buffer.data(), got)) return HttpResult::writeError;
        onProgress (done, total);
    }
}

} // namespace es::win32
