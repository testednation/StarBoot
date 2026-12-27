// AsyncRunner.inc — Non-blocking Job-Object process execution, live log streaming,
// DISM/SFC progress parsing, explicit cancellation, UTF-8/OEM decoding, and SEH crash logging.
#pragma once

#define WM_SB_LOG_LINE    (WM_APP + 10)
#define WM_SB_PROGRESS    (WM_APP + 11)
#define WM_SB_TASK_DONE   (WM_APP + 12)
#define WM_SB_FILE_DONE   (WM_APP + 13)

static HWND g_hProgress = nullptr;
static HWND g_hCancelBtn = nullptr;
static volatile LONG g_asyncBusy = 0;
static volatile LONG g_asyncCancel = 0;
static HANDLE g_asyncJob = nullptr;
static CRITICAL_SECTION g_asyncCs;
static bool g_asyncCsInit = false;

static void InitAsyncSupport() {
    if (!g_asyncCsInit) {
        InitializeCriticalSection(&g_asyncCs);
        g_asyncCsInit = true;
    }
}

// Convert raw child stdout bytes (UTF-8, UTF-16LE, or OEM) cleanly to std::wstring.
static std::wstring DecodeToolOutput(const std::string& raw) {
    if (raw.empty()) return L"";
    // Detect UTF-16LE (BOM or high density of NUL odd bytes from wmic/bcdboot/etc.)
    if (raw.size() >= 2 && static_cast<unsigned char>(raw[0]) == 0xFF && static_cast<unsigned char>(raw[1]) == 0xFE) {
        size_t chars = (raw.size() - 2) / 2;
        std::wstring out(chars, L'\0');
        std::memcpy(&out[0], raw.data() + 2, chars * 2);
        return out;
    }
    if (raw.size() >= 4 && raw[1] == '\0' && raw[3] == '\0' && raw[0] != '\0') {
        size_t chars = raw.size() / 2;
        std::wstring out(chars, L'\0');
        std::memcpy(&out[0], raw.data(), chars * 2);
        return out;
    }
    // Try strict UTF-8 first, then fall back to CP_OEMCP
    int wlen = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, raw.c_str(), static_cast<int>(raw.size()), nullptr, 0);
    UINT cp = CP_UTF8;
    if (wlen <= 0) {
        cp = CP_OEMCP;
        wlen = MultiByteToWideChar(cp, 0, raw.c_str(), static_cast<int>(raw.size()), nullptr, 0);
    }
    if (wlen <= 0) return L"";
    std::wstring w(static_cast<size_t>(wlen), L'\0');
    MultiByteToWideChar(cp, 0, raw.c_str(), static_cast<int>(raw.size()), &w[0], wlen);
    return w;
}

static std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return "";
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), &out[0], n, nullptr, nullptr);
    return out;
}

static std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return L"";
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), &out[0], n);
    return out;
}

// Parse DISM/SFC/CHKDSK percentage like " 42.5%" or "100%". Returns -1 if not found.
static int ExtractPercentFromLine(const std::wstring& line) {
    const size_t pct = line.find(L'%');
    if (pct == std::wstring::npos || pct == 0) return -1;
    size_t i = pct;
    while (i > 0 && (iswdigit(line[i - 1]) || line[i - 1] == L'.')) --i;
    if (i == pct) return -1;
    double val = _wtof(line.substr(i, pct - i).c_str());
    if (val < 0.0 || val > 100.0) return -1;
    return static_cast<int>(val + 0.5);
}

static void PostLogLine(HWND logEdit, const std::wstring& line) {
    if (!g_hMain || !logEdit) return;
    auto* copy = new wchar_t[line.size() + 1];
    std::memcpy(copy, line.c_str(), (line.size() + 1) * sizeof(wchar_t));
    if (!PostMessageW(g_hMain, WM_SB_LOG_LINE, reinterpret_cast<WPARAM>(logEdit), reinterpret_cast<LPARAM>(copy))) {
        delete[] copy;
    }
}

static void PostProgressUpdate(int percent, const std::wstring& status = L"") {
    if (!g_hMain) return;
    wchar_t* copy = nullptr;
    if (!status.empty()) {
        copy = new wchar_t[status.size() + 1];
        std::memcpy(copy, status.c_str(), (status.size() + 1) * sizeof(wchar_t));
    }
    if (!PostMessageW(g_hMain, WM_SB_PROGRESS, static_cast<WPARAM>(percent), reinterpret_cast<LPARAM>(copy))) {
        delete[] copy;
    }
}

static void SetProgressUi(int percent, const wchar_t* statusText) {
    if (g_hProgress) {
        if (percent < 0) {
            // Indeterminate marquee
            LONG_PTR style = GetWindowLongPtrW(g_hProgress, GWL_STYLE);
            if (!(style & PBS_MARQUEE)) SetWindowLongPtrW(g_hProgress, GWL_STYLE, style | PBS_MARQUEE);
            SendMessageW(g_hProgress, PBM_SETMARQUEE, TRUE, 40);
            ShowWindow(g_hProgress, SW_SHOW);
        } else if (percent >= 100) {
            SendMessageW(g_hProgress, PBM_SETMARQUEE, FALSE, 0);
            LONG_PTR style = GetWindowLongPtrW(g_hProgress, GWL_STYLE);
            if (style & PBS_MARQUEE) SetWindowLongPtrW(g_hProgress, GWL_STYLE, style & ~PBS_MARQUEE);
            SendMessageW(g_hProgress, PBM_SETPOS, 100, 0);
        } else {
            SendMessageW(g_hProgress, PBM_SETMARQUEE, FALSE, 0);
            LONG_PTR style = GetWindowLongPtrW(g_hProgress, GWL_STYLE);
            if (style & PBS_MARQUEE) SetWindowLongPtrW(g_hProgress, GWL_STYLE, style & ~PBS_MARQUEE);
            SendMessageW(g_hProgress, PBM_SETPOS, percent, 0);
            ShowWindow(g_hProgress, SW_SHOW);
        }
    }
    if (statusText && statusText[0]) SetStatus(statusText);
}

static void CancelActiveAsyncTask() {
    InterlockedExchange(&g_asyncCancel, 1);
    if (g_asyncCsInit) {
        EnterCriticalSection(&g_asyncCs);
        if (g_asyncJob) {
            TerminateJobObject(g_asyncJob, ERROR_CANCELLED);
        }
        LeaveCriticalSection(&g_asyncCs);
    }
    SetStatus(L"Cancellation requested — stopping active operation...");
}

struct AsyncTaskSpec {
    HWND logEdit = nullptr;
    std::wstring command;
    std::wstring tag;
    std::string stdinData; // Optional scripted stdin (e.g. "A\r\n" for bootrec /rebuildbcd)
    DWORD timeoutMs = 0;   // 0 = unlimited (cancellable by user)
    std::function<void(DWORD exitCode, bool cancelled, const std::wstring& fullOutput)> onDone;
};

struct AsyncTaskResult {
    DWORD exitCode = 0;
    bool cancelled = false;
    std::wstring output;
    std::function<void(DWORD, bool, const std::wstring&)> onDone;
};

static DWORD WINAPI AsyncCommandThread(LPVOID param) {
    std::unique_ptr<AsyncTaskSpec> spec(static_cast<AsyncTaskSpec*>(param));
    auto* result = new AsyncTaskResult();
    result->onDone = spec->onDone;

    SECURITY_ATTRIBUTES sa = {sizeof(sa), nullptr, TRUE};
    HANDLE rdOut = nullptr, wrOut = nullptr;
    HANDLE rdIn = nullptr, wrIn = nullptr;
    if (!CreatePipe(&rdOut, &wrOut, &sa, 0)) {
        PostLogLine(spec->logEdit, spec->tag + L": CreatePipe failed.");
        result->exitCode = GetLastError();
        PostMessageW(g_hMain, WM_SB_TASK_DONE, result->exitCode, reinterpret_cast<LPARAM>(result));
        return 0;
    }
    SetHandleInformation(rdOut, HANDLE_FLAG_INHERIT, 0);

    // Prepare stdin (either NUL device or scripted pipe so tools like bootrec never hang!)
    if (!spec->stdinData.empty()) {
        if (CreatePipe(&rdIn, &wrIn, &sa, 0)) {
            SetHandleInformation(wrIn, HANDLE_FLAG_INHERIT, 0);
            DWORD written = 0;
            WriteFile(wrIn, spec->stdinData.data(), static_cast<DWORD>(spec->stdinData.size()), &written, nullptr);
            CloseHandle(wrIn);
            wrIn = nullptr;
        }
    } else {
        rdIn = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    }

    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli = {};
        jeli.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(job, JobObjectExtendedLimitInformation, &jeli, sizeof(jeli));
    }

    STARTUPINFOW si = {};
    PROCESS_INFORMATION pi = {};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = wrOut;
    si.hStdError = wrOut;
    si.hStdInput = (rdIn && rdIn != INVALID_HANDLE_VALUE) ? rdIn : nullptr;

    std::vector<wchar_t> cmdBuf(spec->command.begin(), spec->command.end());
    cmdBuf.push_back(L'\0');

    BOOL ok = CreateProcessW(nullptr, cmdBuf.data(), nullptr, nullptr, TRUE,
                             CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, nullptr, &si, &pi);
    CloseHandle(wrOut);
    if (rdIn && rdIn != INVALID_HANDLE_VALUE) CloseHandle(rdIn);

    if (!ok) {
        DWORD err = GetLastError();
        CloseHandle(rdOut);
        if (job) CloseHandle(job);
        PostLogLine(spec->logEdit, spec->tag + L": failed to start (error " + std::to_wstring(err) + L")");
        result->exitCode = err;
        PostMessageW(g_hMain, WM_SB_TASK_DONE, err, reinterpret_cast<LPARAM>(result));
        return 0;
    }

    if (job) {
        AssignProcessToJobObject(job, pi.hProcess);
        EnterCriticalSection(&g_asyncCs);
        g_asyncJob = job;
        LeaveCriticalSection(&g_asyncCs);
    }
    ResumeThread(pi.hThread);

    PostProgressUpdate(-1, spec->tag + L": running...");

    std::string rawAll;
    std::string lineBuf;
    char chunk[2048];
    DWORD nRead = 0;
    const ULONGLONG startTick = GetTickCount64();

    while (true) {
        if (InterlockedCompareExchange(&g_asyncCancel, 0, 0) != 0) {
            result->cancelled = true;
            if (job) TerminateJobObject(job, ERROR_CANCELLED);
            else TerminateProcess(pi.hProcess, ERROR_CANCELLED);
            break;
        }
        if (spec->timeoutMs > 0 && (GetTickCount64() - startTick) > spec->timeoutMs) {
            PostLogLine(spec->logEdit, spec->tag + L": timed out — terminating child process.");
            if (job) TerminateJobObject(job, ERROR_TIMEOUT);
            else TerminateProcess(pi.hProcess, ERROR_TIMEOUT);
            result->exitCode = ERROR_TIMEOUT;
            break;
        }
        DWORD avail = 0;
        if (!PeekNamedPipe(rdOut, nullptr, 0, nullptr, &avail, nullptr)) break;
        if (avail == 0) {
            if (WaitForSingleObject(pi.hProcess, 50) == WAIT_OBJECT_0) {
                // Drain remaining bytes
                while (PeekNamedPipe(rdOut, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
                    if (!ReadFile(rdOut, chunk, min<DWORD>(sizeof(chunk), avail), &nRead, nullptr) || !nRead) break;
                    rawAll.append(chunk, nRead);
                    lineBuf.append(chunk, nRead);
                }
                break;
            }
            continue;
        }
        if (!ReadFile(rdOut, chunk, min<DWORD>(sizeof(chunk), avail), &nRead, nullptr) || nRead == 0) break;
        rawAll.append(chunk, nRead);
        lineBuf.append(chunk, nRead);

        // Stream complete lines live to UI
        size_t pos = 0;
        while (true) {
            size_t nl = lineBuf.find_first_of("\r\n", pos);
            if (nl == std::string::npos) break;
            if (nl > pos) {
                std::wstring wline = DecodeToolOutput(lineBuf.substr(pos, nl - pos));
                if (!wline.empty()) {
                    int pct = ExtractPercentFromLine(wline);
                    if (pct >= 0) PostProgressUpdate(pct, spec->tag + L": " + std::to_wstring(pct) + L"%");
                    PostLogLine(spec->logEdit, spec->tag + L"| " + wline);
                }
            }
            pos = nl + 1;
        }
        if (pos > 0) lineBuf.erase(0, pos);
    }

    if (!lineBuf.empty()) {
        std::wstring rem = DecodeToolOutput(lineBuf);
        if (!rem.empty()) PostLogLine(spec->logEdit, spec->tag + L"| " + rem);
    }

    CloseHandle(rdOut);
    WaitForSingleObject(pi.hProcess, 5000);
    DWORD exitCode = 0;
    if (!GetExitCodeProcess(pi.hProcess, &exitCode)) exitCode = 1;
    if (result->cancelled) exitCode = ERROR_CANCELLED;
    result->exitCode = exitCode;
    result->output = DecodeToolOutput(rawAll);

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    EnterCriticalSection(&g_asyncCs);
    if (g_asyncJob == job) g_asyncJob = nullptr;
    LeaveCriticalSection(&g_asyncCs);
    if (job) CloseHandle(job);

    PostLogLine(spec->logEdit, spec->tag + (result->cancelled ? L": cancelled by user" :
                L": finished (exit code " + std::to_wstring(exitCode) + L")"));
    PostProgressUpdate(result->cancelled ? 0 : 100, result->cancelled ? L"Operation cancelled" : L"Ready");
    PostMessageW(g_hMain, WM_SB_TASK_DONE, exitCode, reinterpret_cast<LPARAM>(result));
    return 0;
}

static bool RunCommandAsync(HWND logEdit, const std::wstring& cmd, const wchar_t* tag,
                            std::function<void(DWORD, bool, const std::wstring&)> onDone = nullptr,
                            const std::string& stdinData = "", DWORD timeoutMs = 0) {
    if (InterlockedCompareExchange(&g_asyncBusy, 1, 0) != 0) {
        MessageBoxW(g_hMain, L"Another operation is currently running. Wait for it to finish or click Cancel.",
                    L"StarBoot", MB_ICONINFORMATION);
        return false;
    }
    InterlockedExchange(&g_asyncCancel, 0);
    if (g_hCancelBtn) EnableWindow(g_hCancelBtn, TRUE);

    auto* spec = new AsyncTaskSpec();
    spec->logEdit = logEdit;
    spec->command = cmd;
    spec->tag = tag ? tag : L"CMD";
    spec->stdinData = stdinData;
    spec->timeoutMs = timeoutMs;
    spec->onDone = onDone;

    HANDLE th = CreateThread(nullptr, 0, AsyncCommandThread, spec, 0, nullptr);
    if (!th) {
        delete spec;
        InterlockedExchange(&g_asyncBusy, 0);
        if (g_hCancelBtn) EnableWindow(g_hCancelBtn, FALSE);
        return false;
    }
    CloseHandle(th);
    return true;
}

// Fast bounded synchronous helper ONLY for quick read-only probes (e.g. bcdedit /enum, reagentc /info).
// Uses NUL stdin, strict timeout with process termination (never leaks STILL_ACTIVE), and UTF-8/OEM decode.
static bool RunCapture(HWND logEdit, const wchar_t* cmd, const wchar_t* tag,
                       std::wstring* output = nullptr, DWORD timeoutMs = 15000, bool quietLog = false) {
    if (output) output->clear();
    SECURITY_ATTRIBUTES sa = {sizeof(sa), nullptr, TRUE};
    HANDLE rd = nullptr, wr = nullptr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return false;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    HANDLE nulIn = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);

    STARTUPINFOW si = {};
    PROCESS_INFORMATION pi = {};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = wr;
    si.hStdError = wr;
    si.hStdInput = (nulIn != INVALID_HANDLE_VALUE) ? nulIn : nullptr;

    std::wstring cmdStr(cmd ? cmd : L"");
    std::vector<wchar_t> cmdBuf(cmdStr.begin(), cmdStr.end());
    cmdBuf.push_back(L'\0');

    BOOL ok = CreateProcessW(nullptr, cmdBuf.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    CloseHandle(wr);
    if (nulIn != INVALID_HANDLE_VALUE) CloseHandle(nulIn);
    if (!ok) {
        DWORD err = GetLastError();
        CloseHandle(rd);
        if (!quietLog && logEdit) Log(logEdit, L"%s: failed to start (err %lu)", tag, err);
        return false;
    }

    std::string acc;
    char chunk[4096];
    DWORD n = 0;
    const ULONGLONG t0 = GetTickCount64();
    bool timedOut = false;

    while (true) {
        if (timeoutMs > 0 && (GetTickCount64() - t0) > timeoutMs) {
            timedOut = true;
            TerminateProcess(pi.hProcess, ERROR_TIMEOUT);
            break;
        }
        DWORD avail = 0;
        if (!PeekNamedPipe(rd, nullptr, 0, nullptr, &avail, nullptr)) break;
        if (avail == 0) {
            if (WaitForSingleObject(pi.hProcess, 25) == WAIT_OBJECT_0) {
                while (PeekNamedPipe(rd, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
                    if (!ReadFile(rd, chunk, min<DWORD>(sizeof(chunk), avail), &n, nullptr) || !n) break;
                    acc.append(chunk, n);
                }
                break;
            }
            continue;
        }
        if (!ReadFile(rd, chunk, min<DWORD>(sizeof(chunk), avail), &n, nullptr) || !n) break;
        acc.append(chunk, n);
    }
    CloseHandle(rd);
    WaitForSingleObject(pi.hProcess, 2000);
    DWORD code = timedOut ? ERROR_TIMEOUT : 1;
    if (!timedOut) GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    std::wstring w = DecodeToolOutput(acc);
    if (output) *output = w;
    if (!quietLog && logEdit) {
        if (!w.empty()) {
            size_t pos = 0;
            while (pos < w.size()) {
                size_t e = w.find_first_of(L"\r\n", pos);
                std::wstring line = w.substr(pos, e == std::wstring::npos ? std::wstring::npos : e - pos);
                if (!line.empty()) Log(logEdit, L"%s| %s", tag, line.c_str());
                if (e == std::wstring::npos) break;
                pos = w.find_first_not_of(L"\r\n", e);
            }
        }
        if (timedOut) Log(logEdit, L"%s: timed out after %lu ms", tag, timeoutMs);
        else Log(logEdit, L"%s: exit code %lu", tag, code);
    }
    return !timedOut && code == 0;
}

// ============================================================================
// Structured SEH Crash Handler — writes crash report to persistent disk
// ============================================================================
static LONG WINAPI StarBootCrashFilter(EXCEPTION_POINTERS* ep) {
    wchar_t path[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, path))) {
        wcscat(path, L"\\StarBoot");
        CreateDirectoryW(path, nullptr);
        wcscat(path, L"\\crash.log");
    } else {
        GetModuleFileNameW(nullptr, path, MAX_PATH);
        PathRemoveFileSpecW(path);
        wcscat(path, L"\\StarBoot-crash.log");
    }
    HANDLE h = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        SYSTEMTIME st; GetLocalTime(&st);
        char buf[512];
        DWORD code = ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionCode : 0;
        void* addr = ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionAddress : nullptr;
        int len = std::snprintf(buf, sizeof(buf),
            "[%04u-%02u-%02u %02u:%02u:%02u] StarBoot v%s (%s) FATAL EXCEPTION 0x%08lX at %p\r\n",
            st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
            STARBOOT_VERSION_STR, STARBOOT_ARCH_STR, static_cast<unsigned long>(code), addr);
        DWORD written = 0;
        if (len > 0) WriteFile(h, buf, static_cast<DWORD>(len), &written, nullptr);
        FlushFileBuffers(h);
        CloseHandle(h);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

static void InstallCrashHandler() {
    SetUnhandledExceptionFilter(StarBootCrashFilter);
}
