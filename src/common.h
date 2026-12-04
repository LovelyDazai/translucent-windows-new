#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dwmapi.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

namespace tw
{
inline std::wstring Utf8ToWide(const std::string& s)
{
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (len <= 0) return {};
    std::wstring out(static_cast<size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), len);
    return out;
}

inline std::string WideToUtf8(const std::wstring& w)
{
    if (w.empty()) return {};
    int len = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (len <= 0) return {};
    std::string out(static_cast<size_t>(len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), len, nullptr, nullptr);
    return out;
}

inline std::string TrimAscii(const std::string& s)
{
    size_t a = 0;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    size_t b = s.size();
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

inline std::string ToLowerAscii(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

inline std::wstring ExePath()
{
    std::vector<wchar_t> buf(1024);
    for (;;)
    {
        DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
        if (n == 0) return {};
        if (n < buf.size() - 1) return std::wstring(buf.data(), n);
        buf.resize(buf.size() * 2);
    }
}

inline std::wstring ExeDir()
{
    std::wstring p = ExePath();
    size_t slash = p.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L"." : p.substr(0, slash);
}

inline std::wstring DirName(const std::wstring& path)
{
    size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L"." : path.substr(0, slash);
}

inline std::wstring JoinPath(const std::wstring& dir, const std::wstring& name)
{
    if (dir.empty()) return name;
    if (dir.back() == L'\\' || dir.back() == L'/') return dir + name;
    return dir + L"\\" + name;
}

inline void EnsureDir(const std::wstring& path)
{
    if (path.empty()) return;
    CreateDirectoryW(path.c_str(), nullptr);
}

inline std::wstring AppDataDir()
{
    wchar_t buf[1024]{};
    DWORD n = GetEnvironmentVariableW(L"APPDATA", buf, ARRAYSIZE(buf));
    std::wstring base = (n > 0 && n < ARRAYSIZE(buf)) ? std::wstring(buf, n) : ExeDir();
    std::wstring dir = JoinPath(base, L"TranslucentWindowsNew");
    EnsureDir(dir);
    return dir;
}

inline bool FileModTime(const std::wstring& path, uint64_t& outTicks)
{
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) return false;
    outTicks = (static_cast<uint64_t>(data.ftLastWriteTime.dwHighDateTime) << 32) |
               data.ftLastWriteTime.dwLowDateTime;
    return true;
}

inline RECT RawBounds(HWND hwnd)
{
    RECT r{};
    GetWindowRect(hwnd, &r);
    return r;
}

inline RECT VisibleBounds(HWND hwnd)
{
    RECT r{};
    if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof(r))) &&
        r.right > r.left && r.bottom > r.top)
    {
        return r;
    }
    GetWindowRect(hwnd, &r);
    return r;
}

inline RECT MonitorBounds(HWND hwnd)
{
    HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (mon && GetMonitorInfoW(mon, &mi)) return mi.rcMonitor;
    RECT vs{};
    vs.left = GetSystemMetrics(SM_XVIRTUALSCREEN);
    vs.top = GetSystemMetrics(SM_YVIRTUALSCREEN);
    vs.right = vs.left + GetSystemMetrics(SM_CXVIRTUALSCREEN);
    vs.bottom = vs.top + GetSystemMetrics(SM_CYVIRTUALSCREEN);
    return vs;
}

inline RECT VirtualScreen()
{
    RECT vs{};
    vs.left = GetSystemMetrics(SM_XVIRTUALSCREEN);
    vs.top = GetSystemMetrics(SM_YVIRTUALSCREEN);
    vs.right = vs.left + GetSystemMetrics(SM_CXVIRTUALSCREEN);
    vs.bottom = vs.top + GetSystemMetrics(SM_CYVIRTUALSCREEN);
    return vs;
}

inline bool RectEquals(const RECT& a, const RECT& b)
{
    return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom;
}

inline std::string ClassName(HWND hwnd)
{
    wchar_t buf[256]{};
    int n = GetClassNameW(hwnd, buf, ARRAYSIZE(buf));
    return n > 0 ? WideToUtf8(std::wstring(buf, n)) : std::string();
}

inline std::string WindowTitle(HWND hwnd)
{
    wchar_t buf[512]{};
    int n = GetWindowTextW(hwnd, buf, ARRAYSIZE(buf));
    return n > 0 ? WideToUtf8(std::wstring(buf, n)) : std::string();
}

inline DWORD ProcessId(HWND hwnd)
{
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    return pid;
}

inline std::string ProcessPath(HWND hwnd)
{
    DWORD pid = ProcessId(hwnd);
    if (pid == 0) return {};
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return {};
    wchar_t buf[1024]{};
    DWORD sz = ARRAYSIZE(buf);
    BOOL ok = QueryFullProcessImageNameW(h, 0, buf, &sz);
    CloseHandle(h);
    return ok ? WideToUtf8(std::wstring(buf, sz)) : std::string();
}

inline std::string ProcessName(HWND hwnd)
{
    std::string path = ProcessPath(hwnd);
    size_t slash = path.find_last_of("\\/");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

inline bool IsCurrentProcessElevated()
{
    HANDLE hToken = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hToken)) return false;
    TOKEN_ELEVATION elev{};
    DWORD retLen = 0;
    BOOL ok = GetTokenInformation(hToken, TokenElevation, &elev, sizeof(elev), &retLen);
    CloseHandle(hToken);
    return ok && elev.TokenIsElevated != 0;
}

inline bool IsProcessElevated(DWORD pid)
{
    if (pid == 0) return false;
    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc)
    {
        return GetLastError() == ERROR_ACCESS_DENIED;
    }
    HANDLE hToken = nullptr;
    bool elevated = false;
    if (OpenProcessToken(hProc, TOKEN_QUERY, &hToken))
    {
        TOKEN_ELEVATION elev{};
        DWORD retLen = 0;
        if (GetTokenInformation(hToken, TokenElevation, &elev, sizeof(elev), &retLen))
        {
            elevated = (elev.TokenIsElevated != 0);
        }
        CloseHandle(hToken);
    }
    else if (GetLastError() == ERROR_ACCESS_DENIED)
    {
        elevated = true;
    }
    CloseHandle(hProc);
    return elevated;
}

inline bool IsProcess64Bit(DWORD pid)
{
    if (pid == 0) return false;
    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc) return false;

    using FnIsWow64Process2 = BOOL(WINAPI*)(HANDLE, USHORT*, USHORT*);
    HMODULE hK32 = GetModuleHandleW(L"kernel32.dll");
    auto pIsWow64Process2 = hK32 ? reinterpret_cast<FnIsWow64Process2>(GetProcAddress(hK32, "IsWow64Process2")) : nullptr;

    bool is64 = false;
    if (pIsWow64Process2)
    {
        USHORT procMachine = IMAGE_FILE_MACHINE_UNKNOWN;
        USHORT nativeMachine = IMAGE_FILE_MACHINE_UNKNOWN;
        if (pIsWow64Process2(hProc, &procMachine, &nativeMachine))
        {
            if (procMachine == IMAGE_FILE_MACHINE_UNKNOWN)
            {
                is64 = (nativeMachine == IMAGE_FILE_MACHINE_AMD64 || nativeMachine == IMAGE_FILE_MACHINE_ARM64);
            }
            else
            {
                is64 = (procMachine == IMAGE_FILE_MACHINE_AMD64);
            }
        }
    }
    else
    {
        BOOL isWow64 = FALSE;
        if (IsWow64Process(hProc, &isWow64))
        {
            is64 = !isWow64;
        }
    }

    CloseHandle(hProc);
    return is64;
}

inline bool IsCloaked(HWND hwnd)
{
    int cloaked = 0;
    if (FAILED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked)))) return false;
    return cloaked != 0;
}

inline UINT WindowDpi(HWND hwnd)
{
    UINT dpi = GetDpiForWindow(hwnd);
    return dpi > 0 ? dpi : 96;
}

inline bool IsSystemLightTheme()
{
    DWORD val = 0;
    DWORD sz = sizeof(val);
    if (RegGetValueW(
            HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            L"AppsUseLightTheme",
            RRF_RT_REG_DWORD,
            nullptr,
            &val,
            &sz) == ERROR_SUCCESS)
    {
        return val != 0;
    }
    return false;
}

class Logger
{
public:
    static Logger& Get()
    {
        static Logger instance;
        return instance;
    }

    void Configure(const std::wstring& path, bool verbose, bool mirrorConsole)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        logPath_ = path;
        verbose_ = verbose;
        mirrorConsole_ = mirrorConsole;
    }

    bool Verbose() const { return verbose_; }

    void Info(const std::string& msg) { Write("INFO", msg); }
    void Warn(const std::string& msg) { Write("WARN", msg); }
    void Debug(const std::string& msg)
    {
        if (verbose_) Write("DBG ", msg);
    }

private:
    std::mutex mutex_;
    std::wstring logPath_;
    bool verbose_ = false;
    bool mirrorConsole_ = false;

    void Write(const char* level, const std::string& msg)
    {
        SYSTEMTIME st{};
        GetLocalTime(&st);
        char prefix[64];
        std::snprintf(prefix, sizeof(prefix), "[%02u:%02u:%02u.%03u %s] ",
                      st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, level);
        std::string line = std::string(prefix) + msg + "\n";

        std::lock_guard<std::mutex> lock(mutex_);
        if (mirrorConsole_)
        {
            std::fwrite(line.data(), 1, line.size(), stdout);
            std::fflush(stdout);
        }
        if (logPath_.empty()) return;

        WIN32_FILE_ATTRIBUTE_DATA fad{};
        if (GetFileAttributesExW(logPath_.c_str(), GetFileExInfoStandard, &fad))
        {
            uint64_t sz = (static_cast<uint64_t>(fad.nFileSizeHigh) << 32) | fad.nFileSizeLow;
            if (sz > 2 * 1024 * 1024)
            {
                std::wstring bak = logPath_ + L".old";
                MoveFileExW(logPath_.c_str(), bak.c_str(), MOVEFILE_REPLACE_EXISTING);
            }
        }
        FILE* f = nullptr;
        if (_wfopen_s(&f, logPath_.c_str(), L"ab") == 0 && f)
        {
            std::fwrite(line.data(), 1, line.size(), f);
            std::fclose(f);
        }
    }
};
} // namespace tw
