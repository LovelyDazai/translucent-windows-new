#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <shobjidl.h>
#include <tlhelp32.h>
#include <uxtheme.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <functional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "resource.h"
#include "glass_ui_draw.h"

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "uuid.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "uxtheme.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "shlwapi.lib")

using Microsoft::WRL::ComPtr;

namespace
{
constexpr wchar_t kInstallerClass[] = L"TWNew_Installer";
constexpr wchar_t kDaemonClass[] = L"TranslucentWindowsNew_Daemon";
constexpr wchar_t kUninstallRegKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\TranslucentWindowsNew";
constexpr wchar_t kRunRegKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValueName[] = L"TranslucentWindowsNew";
constexpr wchar_t kAppName[] = L"TranslucentWindowsNew";
constexpr wchar_t kAppVersion[] = L"2.0.0";

// Palette matching Settings UI
constexpr COLORREF kColBg = RGB(0x11, 0x16, 0x21);
constexpr COLORREF kColCard = RGB(0x19, 0x22, 0x32);
constexpr COLORREF kColInputBg = RGB(0x0F, 0x14, 0x1E);
constexpr COLORREF kColBorder = RGB(0x2A, 0x37, 0x4F);
constexpr COLORREF kColBorderHover = RGB(0x43, 0x58, 0x7D);
constexpr COLORREF kColAccent = RGB(0x4C, 0xC2, 0xFF);
constexpr COLORREF kColAccentHover = RGB(0x6B, 0xCE, 0xFF);
constexpr COLORREF kColAccentPress = RGB(0x36, 0xA8, 0xE2);
constexpr COLORREF kColAccentDis = RGB(0x24, 0x49, 0x62);
constexpr COLORREF kColAccentText = RGB(0x0A, 0x14, 0x20);
constexpr COLORREF kColBtnBg = RGB(0x22, 0x2E, 0x43);
constexpr COLORREF kColBtnHover = RGB(0x2C, 0x3C, 0x56);
constexpr COLORREF kColBtnPress = RGB(0x1A, 0x24, 0x35);
constexpr COLORREF kColText = RGB(0xED, 0xF3, 0xFC);
constexpr COLORREF kColMuted = RGB(0x94, 0xA3, 0xB8);
constexpr COLORREF kColError = RGB(0xFF, 0x6B, 0x7A);
constexpr COLORREF kColSuccess = RGB(0x52, 0xE0, 0xA1);

constexpr int kClientW = 600;
constexpr int kClientH = 460;

constexpr UINT WM_APP_PROGRESS = WM_APP + 1;
constexpr UINT WM_APP_DONE = WM_APP + 2;
constexpr UINT WM_APP_CAPTURE_NOW = WM_APP + 3;

enum CtrlId : int
{
    kIdPathTitle = 1001,
    kIdPathEdit = 1002,
    kIdBrowseBtn = 1003,
    kIdOptsTitle = 1004,
    kIdChkDesktop = 1005,
    kIdChkStartMenu = 1006,
    kIdChkAutostart = 1007,
    kIdChkLaunch = 1008,
    kIdStatusLabel = 1009,
    kIdProgress = 1010,
    kIdCancelBtn = 1011,
    kIdInstallBtn = 1012,
};

struct CliOptions
{
    bool silent = false;
    bool uninstall = false;
    bool autostart = false;
    bool noLaunch = false;
    bool forceCleanRun = false;
    bool hasDir = false;
    std::wstring dir;
    bool hasShortcutDir = false;
    std::wstring shortcutDir;
    bool hasCapture = false;
    std::wstring capturePath;
};

struct InstallConfig
{
    std::wstring installDir;
    std::wstring shortcutDir;
    bool createDesktop = true;
    bool createStartMenu = true;
    bool autostart = false;
    bool launchAfter = true;
};

struct ControlVisual
{
    bool isButton = false;
    bool isPrimary = false;
    bool isCheckbox = false;
    bool checked = false;
    bool hovered = false;
};

struct InstallerState
{
    HWND hwnd = nullptr;
    UINT dpi = 96;
    CliOptions cli;

    HBRUSH brBg = nullptr;
    HBRUSH brCard = nullptr;
    HBRUSH brInput = nullptr;
    COLORREF editBg = RGB(0x0F, 0x14, 0x1E);
    bool isLight = false;
    glassui::DibCanvas bg;
    glassui::Backdrop backdrop;
    bool bgDirty = true;
    int bgW = 0;
    int bgH = 0;
    HFONT fontTitle = nullptr;
    HFONT fontSubtitle = nullptr;
    HFONT fontSection = nullptr;
    HFONT fontBody = nullptr;
    HFONT fontSmall = nullptr;
    HICON headerIcon = nullptr;

    HWND hPathTitle = nullptr;
    HWND hPathEdit = nullptr;
    HWND hBrowseBtn = nullptr;
    HWND hOptsTitle = nullptr;
    HWND hChkDesktop = nullptr;
    HWND hChkStartMenu = nullptr;
    HWND hChkAutostart = nullptr;
    HWND hChkLaunch = nullptr;
    HWND hStatusLabel = nullptr;
    HWND hProgress = nullptr;
    HWND hCancelBtn = nullptr;
    HWND hInstallBtn = nullptr;

    RECT rcCard1{};
    RECT rcCard2{};
    RECT rcEditFrame{};
    RECT rcIcon{};
    RECT rcTitle{};
    RECT rcSubtitle{};

    ControlVisual visBrowse{};
    ControlVisual visChkDesktop{};
    ControlVisual visChkStartMenu{};
    ControlVisual visChkAutostart{};
    ControlVisual visChkLaunch{};
    ControlVisual visCancel{};
    ControlVisual visInstall{};

    bool installing = false;
    bool finished = false;
    bool lastError = false;
    std::wstring statusText = L"准备就绪，点击“开始安装”继续。";
    std::thread worker;
};

int ScaleDpi(int dip, UINT dpi)
{
    return MulDiv(dip, static_cast<int>(dpi), 96);
}

std::wstring TrimTrailingSlash(std::wstring path)
{
    while (path.size() > 3 && (path.back() == L'\\' || path.back() == L'/'))
    {
        path.pop_back();
    }
    return path;
}

std::wstring JoinPath(const std::wstring& a, const std::wstring& b)
{
    if (a.empty()) return b;
    if (a.back() == L'\\' || a.back() == L'/') return a + b;
    return a + L"\\" + b;
}

std::wstring ToLowerWide(std::wstring s)
{
    for (wchar_t& c : s)
    {
        c = static_cast<wchar_t>(towlower(c));
    }
    return s;
}

std::wstring NormalizeFullPath(const std::wstring& p)
{
    if (p.empty()) return {};
    DWORD len = GetFullPathNameW(p.c_str(), 0, nullptr, nullptr);
    if (len == 0) return TrimTrailingSlash(p);
    std::vector<wchar_t> buf(len + 1);
    DWORD n = GetFullPathNameW(p.c_str(), len + 1, buf.data(), nullptr);
    if (n == 0) return TrimTrailingSlash(p);
    return TrimTrailingSlash(std::wstring(buf.data(), n));
}

std::wstring ExePath()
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

std::wstring ExeDir()
{
    std::wstring p = ExePath();
    size_t pos = p.find_last_of(L"\\/");
    return pos == std::wstring::npos ? L"." : p.substr(0, pos);
}

bool FileExists(const std::wstring& path)
{
    DWORD attr = GetFileAttributesW(path.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

bool DirExists(const std::wstring& path)
{
    DWORD attr = GetFileAttributesW(path.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

bool EnsureDirectoryTree(const std::wstring& dir)
{
    if (dir.empty()) return false;
    int rc = SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
    return rc == ERROR_SUCCESS || rc == ERROR_ALREADY_EXISTS || rc == ERROR_FILE_EXISTS;
}

std::wstring KnownFolderPath(REFKNOWNFOLDERID id, const wchar_t* envFallback, const wchar_t* subFallback)
{
    PWSTR raw = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_CREATE, nullptr, &raw)) && raw)
    {
        std::wstring out(raw);
        CoTaskMemFree(raw);
        return TrimTrailingSlash(out);
    }
    if (envFallback)
    {
        wchar_t buf[1024]{};
        DWORD n = GetEnvironmentVariableW(envFallback, buf, ARRAYSIZE(buf));
        if (n > 0 && n < ARRAYSIZE(buf))
        {
            std::wstring out(buf, n);
            if (subFallback) out = JoinPath(out, subFallback);
            return TrimTrailingSlash(out);
        }
    }
    return {};
}

std::wstring DefaultInstallDir()
{
    std::wstring localAppData = KnownFolderPath(FOLDERID_LocalAppData, L"LOCALAPPDATA", nullptr);
    if (localAppData.empty()) localAppData = ExeDir();
    return JoinPath(JoinPath(localAppData, L"Programs"), kAppName);
}

std::wstring DesktopShortcutDir(const std::wstring& shortcutOverride)
{
    if (!shortcutOverride.empty())
    {
        return JoinPath(TrimTrailingSlash(shortcutOverride), L"Desktop");
    }
    return KnownFolderPath(FOLDERID_Desktop, L"USERPROFILE", L"Desktop");
}

std::wstring StartMenuFolderDir(const std::wstring& shortcutOverride)
{
    if (!shortcutOverride.empty())
    {
        return JoinPath(JoinPath(TrimTrailingSlash(shortcutOverride), L"StartMenu"), kAppName);
    }
    std::wstring programs = KnownFolderPath(FOLDERID_Programs, L"APPDATA", L"Microsoft\\Windows\\Start Menu\\Programs");
    return JoinPath(programs, kAppName);
}

std::wstring FormatWinError(DWORD err)
{
    wchar_t* msg = nullptr;
    DWORD n = FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, err, 0, reinterpret_cast<LPWSTR>(&msg), 0, nullptr);
    std::wstring out;
    if (n > 0 && msg)
    {
        out.assign(msg, n);
        while (!out.empty() && (out.back() == L'\r' || out.back() == L'\n' || out.back() == L' '))
        {
            out.pop_back();
        }
    }
    if (msg) LocalFree(msg);
    if (out.empty())
    {
        wchar_t buf[32]{};
        swprintf_s(buf, L"错误码 %lu", static_cast<unsigned long>(err));
        out = buf;
    }
    return out;
}

bool GetCurrentUserSid(std::vector<uint8_t>& outSid)
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    DWORD needed = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &needed);
    if (needed == 0)
    {
        CloseHandle(token);
        return false;
    }
    std::vector<uint8_t> buf(needed);
    bool ok = false;
    if (GetTokenInformation(token, TokenUser, buf.data(), needed, &needed))
    {
        auto* tu = reinterpret_cast<TOKEN_USER*>(buf.data());
        DWORD sidLen = GetLengthSid(tu->User.Sid);
        outSid.resize(sidLen);
        if (CopySid(sidLen, outSid.data(), tu->User.Sid))
        {
            ok = true;
        }
    }
    CloseHandle(token);
    return ok;
}

bool IsProcessSameUser(HANDLE hProc, const std::vector<uint8_t>& selfSid)
{
    if (selfSid.empty()) return false;
    HANDLE token = nullptr;
    if (!OpenProcessToken(hProc, TOKEN_QUERY, &token)) return false;
    DWORD needed = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &needed);
    bool same = false;
    if (needed > 0)
    {
        std::vector<uint8_t> buf(needed);
        if (GetTokenInformation(token, TokenUser, buf.data(), needed, &needed))
        {
            auto* tu = reinterpret_cast<TOKEN_USER*>(buf.data());
            same = (EqualSid(tu->User.Sid, const_cast<uint8_t*>(selfSid.data())) != FALSE);
        }
    }
    CloseHandle(token);
    return same;
}

std::vector<DWORD> FindSameUserAppPids(const std::vector<uint8_t>& selfSid)
{
    std::vector<DWORD> pids;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return pids;

    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe))
    {
        do
        {
            if (_wcsicmp(pe.szExeFile, L"TranslucentWindowsNew.exe") == 0)
            {
                HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
                if (hProc)
                {
                    if (selfSid.empty() || IsProcessSameUser(hProc, selfSid))
                    {
                        pids.push_back(pe.th32ProcessID);
                    }
                    CloseHandle(hProc);
                }
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return pids;
}

void StopRunningDaemon()
{
    std::vector<uint8_t> selfSid;
    GetCurrentUserSid(selfSid);

    HWND hDaemon = FindWindowW(kDaemonClass, nullptr);
    bool hadDaemonWnd = (hDaemon != nullptr);
    if (hDaemon)
    {
        PostMessageW(hDaemon, WM_CLOSE, 0, 0);
    }

    DWORD startTick = GetTickCount();
    const DWORD maxWaitMs = hadDaemonWnd ? 3000 : 300;
    for (;;)
    {
        auto pids = FindSameUserAppPids(selfSid);
        HWND curWnd = FindWindowW(kDaemonClass, nullptr);
        if (pids.empty() && curWnd == nullptr)
        {
            return;
        }
        if (GetTickCount() - startTick >= maxWaitMs)
        {
            break;
        }
        Sleep(100);
    }

    auto remaining = FindSameUserAppPids(selfSid);
    for (DWORD pid : remaining)
    {
        HANDLE hProc = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pid);
        if (hProc)
        {
            TerminateProcess(hProc, 0);
            WaitForSingleObject(hProc, 1500);
            CloseHandle(hProc);
        }
    }
}

bool ExtractRcDataToFile(UINT resId, const std::wstring& destPath, uint64_t* outBytes, std::wstring& outErr)
{
    HRSRC hRes = FindResourceW(nullptr, MAKEINTRESOURCEW(resId), RT_RCDATA);
    if (!hRes)
    {
        outErr = L"找不到内置资源 #" + std::to_wstring(resId);
        return false;
    }
    DWORD size = SizeofResource(nullptr, hRes);
    HGLOBAL hMem = LoadResource(nullptr, hRes);
    if (!hMem || size == 0)
    {
        outErr = L"加载内置资源失败 #" + std::to_wstring(resId);
        return false;
    }
    const void* data = LockResource(hMem);
    if (!data)
    {
        outErr = L"锁定内置资源失败 #" + std::to_wstring(resId);
        return false;
    }

    HANDLE hFile = CreateFileW(destPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE)
    {
        DWORD err = GetLastError();
        outErr = L"写入文件失败: " + destPath + L" (" + FormatWinError(err) + L")";
        return false;
    }

    DWORD totalWritten = 0;
    const auto* ptr = static_cast<const uint8_t*>(data);
    while (totalWritten < size)
    {
        DWORD chunk = 0;
        if (!WriteFile(hFile, ptr + totalWritten, size - totalWritten, &chunk, nullptr) || chunk == 0)
        {
            DWORD err = GetLastError();
            CloseHandle(hFile);
            outErr = L"写入数据时出错: " + destPath + L" (" + FormatWinError(err) + L")";
            return false;
        }
        totalWritten += chunk;
    }
    CloseHandle(hFile);
    if (outBytes) *outBytes += size;
    return true;
}

bool CreateShortcutLnk(const std::wstring& lnkPath,
                       const std::wstring& targetPath,
                       const std::wstring& args,
                       const std::wstring& workDir,
                       const std::wstring& iconPath,
                       const std::wstring& description)
{
    ComPtr<IShellLinkW> psl;
    HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&psl));
    if (FAILED(hr)) return false;

    psl->SetPath(targetPath.c_str());
    if (!args.empty()) psl->SetArguments(args.c_str());
    if (!workDir.empty()) psl->SetWorkingDirectory(workDir.c_str());
    if (!iconPath.empty()) psl->SetIconLocation(iconPath.c_str(), 0);
    if (!description.empty()) psl->SetDescription(description.c_str());

    ComPtr<IPersistFile> ppf;
    hr = psl.As(&ppf);
    if (FAILED(hr)) return false;

    hr = ppf->Save(lnkPath.c_str(), TRUE);
    return SUCCEEDED(hr);
}

bool WriteRegString(HKEY root, const wchar_t* subKey, const wchar_t* valueName, const std::wstring& val)
{
    HKEY hKey = nullptr;
    LONG rc = RegCreateKeyExW(root, subKey, 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &hKey, nullptr);
    if (rc != ERROR_SUCCESS) return false;
    DWORD bytes = static_cast<DWORD>((val.size() + 1) * sizeof(wchar_t));
    rc = RegSetValueExW(hKey, valueName, 0, REG_SZ, reinterpret_cast<const BYTE*>(val.c_str()), bytes);
    RegCloseKey(hKey);
    return rc == ERROR_SUCCESS;
}

bool WriteRegDword(HKEY root, const wchar_t* subKey, const wchar_t* valueName, DWORD val)
{
    HKEY hKey = nullptr;
    LONG rc = RegCreateKeyExW(root, subKey, 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &hKey, nullptr);
    if (rc != ERROR_SUCCESS) return false;
    rc = RegSetValueExW(hKey, valueName, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&val), sizeof(val));
    RegCloseKey(hKey);
    return rc == ERROR_SUCCESS;
}

bool ReadRegString(HKEY root, const wchar_t* subKey, const wchar_t* valueName, std::wstring& out)
{
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(root, subKey, 0, KEY_QUERY_VALUE, &hKey) != ERROR_SUCCESS) return false;
    DWORD type = 0;
    DWORD bytes = 0;
    LONG rc = RegQueryValueExW(hKey, valueName, nullptr, &type, nullptr, &bytes);
    if (rc != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ) || bytes < sizeof(wchar_t))
    {
        RegCloseKey(hKey);
        return false;
    }
    std::vector<wchar_t> buf(bytes / sizeof(wchar_t) + 2, L'\0');
    rc = RegQueryValueExW(hKey, valueName, nullptr, &type, reinterpret_cast<BYTE*>(buf.data()), &bytes);
    RegCloseKey(hKey);
    if (rc != ERROR_SUCCESS) return false;
    out = buf.data();
    return true;
}

bool RunInstall(const InstallConfig& cfg,
                const std::function<void(int, const std::wstring&)>& onProgress,
                std::wstring& outErr)
{
    HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    bool comInit = SUCCEEDED(comHr);

    auto report = [&](int pct, const std::wstring& msg)
    {
        if (onProgress) onProgress(pct, msg);
    };

    std::wstring installDir = NormalizeFullPath(cfg.installDir);
    if (installDir.empty())
    {
        outErr = L"安装路径不能为空。";
        if (comInit) CoUninitialize();
        return false;
    }

    report(8, L"正在停止运行中的 TranslucentWindowsNew...");
    StopRunningDaemon();

    report(18, L"正在创建安装目录...");
    std::wstring presetsDir = JoinPath(installDir, L"presets");
    if (!EnsureDirectoryTree(installDir) || !EnsureDirectoryTree(presetsDir))
    {
        outErr = L"无法创建安装目录: " + installDir;
        if (comInit) CoUninitialize();
        return false;
    }

    struct PayloadEntry
    {
        UINT id;
        const wchar_t* relPath;
        bool upgradePreserve;
    };

    const PayloadEntry payloads[] = {
        {IDR_PAYLOAD_EXE, L"TranslucentWindowsNew.exe", false},
        {IDR_PAYLOAD_CONFIG, L"config.yaml", true},
        {IDR_PAYLOAD_README, L"README.md", false},
        {IDR_PAYLOAD_README_ZH, L"README.zh-CN.md", false},
        {IDR_PAYLOAD_ICO, L"app.ico", false},
        {IDR_PAYLOAD_PRESET_CSS, L"presets\\glass-theme.css", false},
        {IDR_PAYLOAD_PRESET_MD, L"presets\\antigravity-vscode-native.md", false},
        {IDR_PAYLOAD_PRESET_WT, L"presets\\windows-terminal-snippet.json", false},
    };

    uint64_t totalBytes = 0;
    int step = 0;
    for (const auto& item : payloads)
    {
        ++step;
        int pct = 22 + step * 7;
        std::wstring dst = JoinPath(installDir, item.relPath);
        if (item.upgradePreserve && FileExists(dst))
        {
            report(pct, L"保留现有配置文件 config.yaml...");
            continue;
        }
        report(pct, std::wstring(L"正在释放 ") + item.relPath + L"...");
        if (!ExtractRcDataToFile(item.id, dst, &totalBytes, outErr))
        {
            if (comInit) CoUninitialize();
            return false;
        }
    }

    report(74, L"正在写入卸载程序...");
    std::wstring selfPath = NormalizeFullPath(ExePath());
    std::wstring uninstallExe = NormalizeFullPath(JoinPath(installDir, L"Uninstall.exe"));
    if (_wcsicmp(selfPath.c_str(), uninstallExe.c_str()) != 0)
    {
        if (!CopyFileW(selfPath.c_str(), uninstallExe.c_str(), FALSE))
        {
            DWORD err = GetLastError();
            outErr = L"复制 Uninstall.exe 失败 (" + FormatWinError(err) + L")";
            if (comInit) CoUninitialize();
            return false;
        }
    }

    std::wstring targetExe = JoinPath(installDir, L"TranslucentWindowsNew.exe");
    std::wstring configPath = JoinPath(installDir, L"config.yaml");
    std::wstring iconPath = JoinPath(installDir, L"app.ico");
    std::wstring launchArgs = L"--show-ui --config \"" + configPath + L"\"";

    report(82, L"正在创建快捷方式...");
    if (cfg.createStartMenu)
    {
        std::wstring smDir = StartMenuFolderDir(cfg.shortcutDir);
        if (!smDir.empty() && EnsureDirectoryTree(smDir))
        {
            CreateShortcutLnk(
                JoinPath(smDir, L"TranslucentWindowsNew.lnk"),
                targetExe,
                launchArgs,
                installDir,
                iconPath,
                L"TranslucentWindowsNew 混合 GPU 毛玻璃美化工具");
            CreateShortcutLnk(
                JoinPath(smDir, L"卸载 TranslucentWindowsNew.lnk"),
                uninstallExe,
                L"--uninstall",
                installDir,
                iconPath,
                L"卸载 TranslucentWindowsNew");
        }
    }

    if (cfg.createDesktop)
    {
        std::wstring dtDir = DesktopShortcutDir(cfg.shortcutDir);
        if (!dtDir.empty() && EnsureDirectoryTree(dtDir))
        {
            CreateShortcutLnk(
                JoinPath(dtDir, L"TranslucentWindowsNew.lnk"),
                targetExe,
                launchArgs,
                installDir,
                iconPath,
                L"TranslucentWindowsNew 混合 GPU 毛玻璃美化工具");
        }
    }

    report(90, L"正在注册卸载信息...");
    DWORD estKb = static_cast<DWORD>(std::max<uint64_t>(1, (totalBytes + 1023) / 1024));
    std::wstring uninstCmd = L"\"" + uninstallExe + L"\" --uninstall";
    WriteRegString(HKEY_CURRENT_USER, kUninstallRegKey, L"DisplayName", kAppName);
    WriteRegString(HKEY_CURRENT_USER, kUninstallRegKey, L"DisplayVersion", kAppVersion);
    WriteRegString(HKEY_CURRENT_USER, kUninstallRegKey, L"Publisher", kAppName);
    WriteRegString(HKEY_CURRENT_USER, kUninstallRegKey, L"InstallLocation", installDir);
    WriteRegString(HKEY_CURRENT_USER, kUninstallRegKey, L"DisplayIcon", iconPath);
    WriteRegString(HKEY_CURRENT_USER, kUninstallRegKey, L"UninstallString", uninstCmd);
    WriteRegDword(HKEY_CURRENT_USER, kUninstallRegKey, L"NoModify", 1);
    WriteRegDword(HKEY_CURRENT_USER, kUninstallRegKey, L"NoRepair", 1);
    WriteRegDword(HKEY_CURRENT_USER, kUninstallRegKey, L"EstimatedSize", estKb);

    if (cfg.autostart)
    {
        report(95, L"正在配置开机自动启动...");
        std::wstring runCmd = L"\"" + targetExe + L"\" --config \"" + configPath + L"\" --background";
        WriteRegString(HKEY_CURRENT_USER, kRunRegKey, kRunValueName, runCmd);
    }

    report(100, L"安装完成！");
    if (comInit) CoUninitialize();
    return true;
}

bool LaunchInstalledUi(const std::wstring& installDir)
{
    std::wstring dir = NormalizeFullPath(installDir);
    std::wstring exe = JoinPath(dir, L"TranslucentWindowsNew.exe");
    std::wstring cfg = JoinPath(dir, L"config.yaml");
    std::wstring cmdLine = L"\"" + exe + L"\" --show-ui --config \"" + cfg + L"\"";

    std::vector<wchar_t> cmdBuf(cmdLine.begin(), cmdLine.end());
    cmdBuf.push_back(L'\0');

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.c_str(), cmdBuf.data(), nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &si, &pi))
    {
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

void SpawnSelfCleanupCmd(const std::wstring& installDir)
{
    std::wstring uninstallExe = JoinPath(installDir, L"Uninstall.exe");
    std::wstring cmdLine = L"cmd.exe /C ping 127.0.0.1 -n 2 >NUL & del /F /Q \"" +
                           uninstallExe + L"\" & rmdir /S /Q \"" + installDir + L"\"";
    std::vector<wchar_t> buf(cmdLine.begin(), cmdLine.end());
    buf.push_back(L'\0');

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(nullptr, buf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
    {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}

int RunUninstall(const CliOptions& cli)
{
    std::wstring installDir;
    if (cli.hasDir && !cli.dir.empty())
    {
        installDir = NormalizeFullPath(cli.dir);
    }
    else if (!ReadRegString(HKEY_CURRENT_USER, kUninstallRegKey, L"InstallLocation", installDir) || installDir.empty())
    {
        installDir = NormalizeFullPath(ExeDir());
    }
    else
    {
        installDir = NormalizeFullPath(installDir);
    }

    if (!cli.silent)
    {
        std::wstring prompt = L"确定要卸载 TranslucentWindowsNew 吗？\n\n安装目录: " + installDir +
                              L"\n这将移除程序文件、快捷方式及卸载注册表项。";
        int ans = MessageBoxW(nullptr, prompt.c_str(), L"卸载 TranslucentWindowsNew",
                              MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2);
        if (ans != IDYES) return 0;
    }

    StopRunningDaemon();

    std::wstring runVal;
    if (ReadRegString(HKEY_CURRENT_USER, kRunRegKey, kRunValueName, runVal))
    {
        std::wstring runLower = ToLowerWide(runVal);
        std::wstring dirLower = ToLowerWide(installDir);
        if (cli.forceCleanRun || (!dirLower.empty() && runLower.find(dirLower) != std::wstring::npos))
        {
            HKEY hRun = nullptr;
            if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunRegKey, 0, KEY_SET_VALUE, &hRun) == ERROR_SUCCESS)
            {
                RegDeleteValueW(hRun, kRunValueName);
                RegCloseKey(hRun);
            }
        }
    }

    RegDeleteTreeW(HKEY_CURRENT_USER, kUninstallRegKey);

    std::wstring dtDir = DesktopShortcutDir(cli.shortcutDir);
    if (!dtDir.empty())
    {
        DeleteFileW(JoinPath(dtDir, L"TranslucentWindowsNew.lnk").c_str());
    }

    std::wstring smDir = StartMenuFolderDir(cli.shortcutDir);
    if (!smDir.empty())
    {
        DeleteFileW(JoinPath(smDir, L"TranslucentWindowsNew.lnk").c_str());
        DeleteFileW(JoinPath(smDir, L"卸载 TranslucentWindowsNew.lnk").c_str());
        RemoveDirectoryW(smDir.c_str());
    }

    if (!installDir.empty() && DirExists(installDir))
    {
        const wchar_t* filesToDelete[] = {
            L"TranslucentWindowsNew.exe",
            L"config.yaml",
            L"README.md",
            L"README.zh-CN.md",
            L"app.ico",
            L"translucent-new.log",
            L"presets\\glass-theme.css",
            L"presets\\antigravity-vscode-native.md",
            L"presets\\windows-terminal-snippet.json",
        };
        for (const wchar_t* rel : filesToDelete)
        {
            DeleteFileW(JoinPath(installDir, rel).c_str());
        }
        RemoveDirectoryW(JoinPath(installDir, L"presets").c_str());
        SpawnSelfCleanupCmd(installDir);
    }

    if (!cli.silent)
    {
        MessageBoxW(nullptr, L"TranslucentWindowsNew 已成功卸载。", L"卸载完成", MB_OK | MB_ICONINFORMATION);
    }
    return 0;
}

bool CaptureWindowToPng(HWND hwnd, const std::wstring& outPath)
{
    if (!hwnd || outPath.empty()) return false;
    RECT rc{};
    if (!GetWindowRect(hwnd, &rc)) return false;
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return false;

    HDC screenDc = GetDC(nullptr);
    if (!screenDc) return false;
    HDC memDc = CreateCompatibleDC(screenDc);
    HBITMAP hBmp = CreateCompatibleBitmap(screenDc, w, h);
    if (!memDc || !hBmp)
    {
        if (hBmp) DeleteObject(hBmp);
        if (memDc) DeleteDC(memDc);
        ReleaseDC(nullptr, screenDc);
        return false;
    }

    HGDIOBJ oldObj = SelectObject(memDc, hBmp);
    RECT fillRc{0, 0, w, h};
    HBRUSH bgBr = CreateSolidBrush(kColBg);
    FillRect(memDc, &fillRc, bgBr);
    DeleteObject(bgBr);

    BOOL ok = PrintWindow(hwnd, memDc, PW_RENDERFULLCONTENT);
    if (!ok)
    {
        ok = PrintWindow(hwnd, memDc, 0);
    }
    SelectObject(memDc, oldObj);
    DeleteDC(memDc);
    ReleaseDC(nullptr, screenDc);

    if (!ok)
    {
        DeleteObject(hBmp);
        return false;
    }

    HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    bool comInit = SUCCEEDED(comHr);

    bool saved = false;
    {
        ComPtr<IWICImagingFactory> factory;
        if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))))
        {
            ComPtr<IWICBitmap> wicBmp;
            if (SUCCEEDED(factory->CreateBitmapFromHBITMAP(hBmp, nullptr, WICBitmapIgnoreAlpha, &wicBmp)))
            {
                ComPtr<IWICStream> stream;
                if (SUCCEEDED(factory->CreateStream(&stream)) &&
                    SUCCEEDED(stream->InitializeFromFilename(outPath.c_str(), GENERIC_WRITE)))
                {
                    ComPtr<IWICBitmapEncoder> encoder;
                    if (SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) &&
                        SUCCEEDED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)))
                    {
                        ComPtr<IWICBitmapFrameEncode> frame;
                        if (SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr)) &&
                            SUCCEEDED(frame->Initialize(nullptr)) &&
                            SUCCEEDED(frame->SetSize(static_cast<UINT>(w), static_cast<UINT>(h))))
                        {
                            WICPixelFormatGUID fmt = GUID_WICPixelFormat24bppBGR;
                            frame->SetPixelFormat(&fmt);
                            if (SUCCEEDED(frame->WriteSource(wicBmp.Get(), nullptr)) &&
                                SUCCEEDED(frame->Commit()) &&
                                SUCCEEDED(encoder->Commit()))
                            {
                                saved = true;
                            }
                        }
                    }
                }
            }
        }
    }

    if (comInit) CoUninitialize();
    DeleteObject(hBmp);
    return saved;
}

void ApplyWindowThemeAttributes(HWND hwnd, bool light)
{
    BOOL dark = light ? FALSE : TRUE;
    DwmSetWindowAttribute(hwnd, static_cast<DWMWINDOWATTRIBUTE>(20), &dark, sizeof(dark));
    DWORD corner = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(hwnd, static_cast<DWMWINDOWATTRIBUTE>(33), &corner, sizeof(corner));
}

HFONT CreateUiFont(int ptDip, int weight, UINT dpi)
{
    LOGFONTW lf{};
    lf.lfHeight = -MulDiv(ptDip, static_cast<int>(dpi), 72);
    lf.lfWeight = weight;
    lf.lfQuality = CLEARTYPE_QUALITY;
    wcsncpy_s(lf.lfFaceName, L"Microsoft YaHei UI", _TRUNCATE);
    return CreateFontIndirectW(&lf);
}

void DestroyFonts(InstallerState* st)
{
    auto del = [](HFONT& f)
    {
        if (f)
        {
            DeleteObject(f);
            f = nullptr;
        }
    };
    del(st->fontTitle);
    del(st->fontSubtitle);
    del(st->fontSection);
    del(st->fontBody);
    del(st->fontSmall);
}

void RebuildResourcesForDpi(InstallerState* st)
{
    DestroyFonts(st);
    st->fontTitle = CreateUiFont(15, FW_SEMIBOLD, st->dpi);
    st->fontSubtitle = CreateUiFont(9, FW_NORMAL, st->dpi);
    st->fontSection = CreateUiFont(10, FW_SEMIBOLD, st->dpi);
    st->fontBody = CreateUiFont(9, FW_NORMAL, st->dpi);
    st->fontSmall = CreateUiFont(9, FW_NORMAL, st->dpi);

    if (st->headerIcon)
    {
        DestroyIcon(st->headerIcon);
        st->headerIcon = nullptr;
    }
    int icoPx = ScaleDpi(48, st->dpi);
    st->headerIcon = static_cast<HICON>(LoadImageW(
        GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, icoPx, icoPx, LR_DEFAULTCOLOR));
}

LRESULT CALLBACK HoverSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR /*id*/, DWORD_PTR refData)
{
    auto* vis = reinterpret_cast<ControlVisual*>(refData);
    if (vis)
    {
        if (msg == WM_MOUSEMOVE)
        {
            if (!vis->hovered)
            {
                vis->hovered = true;
                TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
                TrackMouseEvent(&tme);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
        }
        else if (msg == WM_MOUSELEAVE)
        {
            if (vis->hovered)
            {
                vis->hovered = false;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
        }
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

struct InstallPal
{
    COLORREF text;
    COLORREF muted;
    COLORREF accent;
    COLORREF accentText;
    COLORREF error;
    COLORREF success;
};

InstallPal GetPal(const InstallerState* st)
{
    if (st->isLight)
    {
        return { RGB(0x1E, 0x29, 0x3B), RGB(0x64, 0x74, 0x8B), RGB(0x0E, 0xA5, 0xE9), RGB(0xFF, 0xFF, 0xFF), RGB(0xDC, 0x26, 0x26), RGB(0x05, 0x96, 0x69) };
    }
    return { kColText, kColMuted, kColAccent, kColAccentText, kColError, kColSuccess };
}

void RebuildBackground(InstallerState* st)
{
    RECT cl{};
    GetClientRect(st->hwnd, &cl);
    int w = cl.right - cl.left;
    int h = cl.bottom - cl.top;
    if (w <= 0 || h <= 0) return;

    InstallPal p = GetPal(st);
    st->bg.Resize(w, h);
    st->backdrop.Render(st->bg, st->isLight);
    st->bgW = w;
    st->bgH = h;
    st->bgDirty = false;

    const float rad = static_cast<float>(ScaleDpi(14, st->dpi));
    glassui::DrawGlassCard(st->bg, glassui::ToRectF(st->rcCard1), rad, st->isLight);
    glassui::DrawGlassCard(st->bg, glassui::ToRectF(st->rcCard2), rad, st->isLight);
    glassui::DrawGlassInset(st->bg, glassui::ToRectF(st->rcEditFrame), static_cast<float>(ScaleDpi(10, st->dpi)), st->isLight);

    HDC dc = st->bg.dc;
    SetBkMode(dc, TRANSPARENT);
    if (st->headerIcon)
    {
        int icoPx = ScaleDpi(48, st->dpi);
        DrawIconEx(dc, st->rcIcon.left, st->rcIcon.top, st->headerIcon, icoPx, icoPx, 0, nullptr, DI_NORMAL);
    }
    HGDIOBJ oldFont = SelectObject(dc, st->fontTitle);
    SetTextColor(dc, p.text);
    RECT titleRc = st->rcTitle;
    DrawTextW(dc, L"TranslucentWindowsNew 安装向导", -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dc, st->fontSubtitle);
    SetTextColor(dc, p.muted);
    RECT subRc = st->rcSubtitle;
    DrawTextW(dc, L"Windows 11 混合 GPU 毛玻璃美化工具 · v2.0.0", -1, &subRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dc, oldFont);

    // The path EDIT sits inside the recessed capsule: match its solid background to the glass beneath it.
    COLORREF editBg = st->bg.PixelRef((st->rcEditFrame.left + st->rcEditFrame.right) / 2,
                                      (st->rcEditFrame.top + st->rcEditFrame.bottom) / 2);
    if (st->brInput) DeleteObject(st->brInput);
    st->brInput = CreateSolidBrush(editBg);
    st->editBg = editBg;

    COLORREF a = st->bg.PixelRef(w / 4, 1);
    COLORREF b = st->bg.PixelRef(w / 2, 1);
    COLORREF c = st->bg.PixelRef(w * 3 / 4, 1);
    COLORREF cap = RGB((GetRValue(a) + GetRValue(b) + GetRValue(c)) / 3,
                       (GetGValue(a) + GetGValue(b) + GetGValue(c)) / 3,
                       (GetBValue(a) + GetBValue(b) + GetBValue(c)) / 3);
    COLORREF txt = p.text;
    DwmSetWindowAttribute(st->hwnd, static_cast<DWMWINDOWATTRIBUTE>(35), &cap, sizeof(cap));
    DwmSetWindowAttribute(st->hwnd, static_cast<DWMWINDOWATTRIBUTE>(34), &cap, sizeof(cap));
    DwmSetWindowAttribute(st->hwnd, static_cast<DWMWINDOWATTRIBUTE>(36), &txt, sizeof(txt));
}

const glassui::DibCanvas& EnsureBackground(InstallerState* st)
{
    RECT cl{};
    GetClientRect(st->hwnd, &cl);
    if (st->bgDirty || !st->bg.px || st->bgW != cl.right - cl.left || st->bgH != cl.bottom - cl.top)
    {
        RebuildBackground(st);
    }
    return st->bg;
}

bool SliceForControl(InstallerState* st, HWND ctrl, glassui::DibCanvas& out)
{
    RECT r{};
    if (!ctrl || !GetWindowRect(ctrl, &r)) return false;
    POINT tl{ r.left, r.top };
    ScreenToClient(st->hwnd, &tl);
    const glassui::DibCanvas& bg = EnsureBackground(st);
    if (!bg.px) return false;
    out.CopyFrom(bg, tl.x, tl.y, r.right - r.left, r.bottom - r.top);
    return out.px != nullptr;
}

LRESULT CALLBACK ProgressPaintSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR /*id*/, DWORD_PTR refData)
{
    if (msg == WM_ERASEBKGND)
    {
        return 1;
    }
    if (msg == WM_NCPAINT)
    {
        return 0;
    }
    if (msg == WM_NCCALCSIZE && wp == TRUE)
    {
        return 0;
    }
    if (msg == WM_PAINT || msg == WM_PRINTCLIENT)
    {
        auto* st = reinterpret_cast<InstallerState*>(refData);
        PAINTSTRUCT ps{};
        HDC dc = (msg == WM_PAINT) ? BeginPaint(hwnd, &ps) : reinterpret_cast<HDC>(wp);
        glassui::DibCanvas c;
        if (st && SliceForControl(st, hwnd, c))
        {
            InstallPal p = GetPal(st);
            int pos = std::clamp(static_cast<int>(SendMessageW(hwnd, PBM_GETPOS, 0, 0)), 0, 100);
            float w = static_cast<float>(c.w);
            float h = static_cast<float>(c.h);
            glassui::RectF track{ 0.5f, 0.5f, w - 0.5f, h - 0.5f };
            glassui::DrawGlassInset(c, track, h * 0.5f, st->isLight);
            if (pos > 0)
            {
                float fillW = (std::max)(h - 2.0f, (w - 2.0f) * static_cast<float>(pos) / 100.0f);
                glassui::RectF fill{ 1.5f, 1.5f, 1.5f + fillW, h - 1.5f };
                glassui::Color acc = glassui::FromRef(p.accent, 1.0f);
                glassui::FillGradient(c, fill, (fill.y1 - fill.y0) * 0.5f,
                                      glassui::Rgba((std::min)(255.0f, acc.r + 46.0f), (std::min)(255.0f, acc.g + 46.0f), (std::min)(255.0f, acc.b + 46.0f), 0.98f),
                                      glassui::Rgba(acc.r, acc.g, acc.b, 0.98f));
                glassui::StrokeGradient(c, fill, (fill.y1 - fill.y0) * 0.5f, 1.0f, 0.0f,
                                        glassui::Rgba(255, 255, 255, 0.70f), glassui::Rgba(255, 255, 255, 0.18f), glassui::Rgba(255, 255, 255, 0.40f));
            }
            c.Present(dc, 0, 0);
        }
        if (msg == WM_PAINT) EndPaint(hwnd, &ps);
        return 0;
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

void LayoutControls(InstallerState* st)
{
    auto S = [&](int dip) { return ScaleDpi(dip, st->dpi); };

    st->rcIcon = {S(22), S(20), S(70), S(68)};
    st->rcTitle = {S(84), S(20), S(580), S(48)};
    st->rcSubtitle = {S(84), S(50), S(580), S(72)};

    st->rcCard1 = {S(20), S(88), S(580), S(180)};
    st->rcCard2 = {S(20), S(194), S(580), S(352)};
    st->rcEditFrame = {S(36), S(130), S(480), S(164)};

    MoveWindow(st->hPathTitle, S(36), S(102), S(200), S(20), TRUE);
    MoveWindow(st->hPathEdit, S(46), S(138), S(424), S(20), TRUE);
    MoveWindow(st->hBrowseBtn, S(490), S(130), S(74), S(34), TRUE);

    MoveWindow(st->hOptsTitle, S(36), S(206), S(200), S(20), TRUE);
    MoveWindow(st->hChkDesktop, S(36), S(234), S(520), S(26), TRUE);
    MoveWindow(st->hChkStartMenu, S(36), S(262), S(520), S(26), TRUE);
    MoveWindow(st->hChkAutostart, S(36), S(290), S(520), S(26), TRUE);
    MoveWindow(st->hChkLaunch, S(36), S(318), S(520), S(26), TRUE);

    MoveWindow(st->hStatusLabel, S(20), S(366), S(560), S(20), TRUE);
    MoveWindow(st->hProgress, S(20), S(390), S(560), S(12), TRUE);
    MoveWindow(st->hCancelBtn, S(346), S(412), S(104), S(34), TRUE);
    MoveWindow(st->hInstallBtn, S(462), S(412), S(118), S(34), TRUE);

    SendMessageW(st->hPathTitle, WM_SETFONT, reinterpret_cast<WPARAM>(st->fontSection), TRUE);
    SendMessageW(st->hPathEdit, WM_SETFONT, reinterpret_cast<WPARAM>(st->fontBody), TRUE);
    SendMessageW(st->hBrowseBtn, WM_SETFONT, reinterpret_cast<WPARAM>(st->fontBody), TRUE);
    SendMessageW(st->hOptsTitle, WM_SETFONT, reinterpret_cast<WPARAM>(st->fontSection), TRUE);
    SendMessageW(st->hChkDesktop, WM_SETFONT, reinterpret_cast<WPARAM>(st->fontBody), TRUE);
    SendMessageW(st->hChkStartMenu, WM_SETFONT, reinterpret_cast<WPARAM>(st->fontBody), TRUE);
    SendMessageW(st->hChkAutostart, WM_SETFONT, reinterpret_cast<WPARAM>(st->fontBody), TRUE);
    SendMessageW(st->hChkLaunch, WM_SETFONT, reinterpret_cast<WPARAM>(st->fontBody), TRUE);
    SendMessageW(st->hStatusLabel, WM_SETFONT, reinterpret_cast<WPARAM>(st->fontSmall), TRUE);
    SendMessageW(st->hCancelBtn, WM_SETFONT, reinterpret_cast<WPARAM>(st->fontBody), TRUE);
    SendMessageW(st->hInstallBtn, WM_SETFONT, reinterpret_cast<WPARAM>(st->fontSection), TRUE);
}

void DrawOwnerButton(const DRAWITEMSTRUCT* dis, InstallerState* st, const ControlVisual* vis)
{
    glassui::DibCanvas c;
    if (!SliceForControl(st, dis->hwndItem, c)) return;
    InstallPal p = GetPal(st);

    bool disabled = (dis->itemState & ODS_DISABLED) != 0;
    bool pressed = (dis->itemState & ODS_SELECTED) != 0;
    glassui::GlassButtonKind kind = vis->isPrimary ? glassui::GlassButtonKind::Primary : glassui::GlassButtonKind::Secondary;

    glassui::RectF body{ static_cast<float>(ScaleDpi(1, st->dpi)), static_cast<float>(ScaleDpi(1, st->dpi)),
                         static_cast<float>(c.w - ScaleDpi(1, st->dpi)), static_cast<float>(c.h - ScaleDpi(4, st->dpi)) };
    glassui::DrawGlassButton(c, body, static_cast<float>(ScaleDpi(10, st->dpi)), st->isLight, kind, vis->hovered, pressed, disabled,
                             glassui::FromRef(p.accent));

    COLORREF textCol = p.text;
    if (disabled) textCol = p.muted;
    else if (vis->isPrimary) textCol = p.accentText;

    wchar_t text[128]{};
    GetWindowTextW(dis->hwndItem, text, ARRAYSIZE(text));
    HFONT font = vis->isPrimary ? st->fontSection : st->fontBody;
    SelectObject(c.dc, font);
    SetBkMode(c.dc, TRANSPARENT);
    SetTextColor(c.dc, textCol);
    int off = pressed ? 1 : 0;
    RECT rc{ 0, off, c.w, c.h - ScaleDpi(3, st->dpi) + off };
    DrawTextW(c.dc, text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    c.Present(dis->hDC, 0, 0);
}

void DrawOwnerCheckbox(const DRAWITEMSTRUCT* dis, InstallerState* st, const ControlVisual* vis)
{
    glassui::DibCanvas c;
    if (!SliceForControl(st, dis->hwndItem, c)) return;
    InstallPal p = GetPal(st);
    bool disabled = (dis->itemState & ODS_DISABLED) != 0;

    float boxSz = static_cast<float>(ScaleDpi(18, st->dpi));
    float boxY = (static_cast<float>(c.h) - boxSz) * 0.5f;
    float boxX = static_cast<float>(ScaleDpi(2, st->dpi));
    glassui::RectF box{ boxX, boxY, boxX + boxSz, boxY + boxSz };
    glassui::DrawGlassCheckbox(c, box, st->isLight, vis->checked, vis->hovered, disabled, glassui::FromRef(p.accent));

    wchar_t text[256]{};
    GetWindowTextW(dis->hwndItem, text, ARRAYSIZE(text));
    SelectObject(c.dc, st->fontBody);
    SetBkMode(c.dc, TRANSPARENT);
    SetTextColor(c.dc, disabled ? p.muted : p.text);
    RECT txtRc{ static_cast<LONG>(box.x1) + ScaleDpi(10, st->dpi), 0, c.w, c.h };
    DrawTextW(c.dc, text, -1, &txtRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    c.Present(dis->hDC, 0, 0);
}

void DrawOwnerStatic(const DRAWITEMSTRUCT* dis, InstallerState* st)
{
    glassui::DibCanvas c;
    if (!SliceForControl(st, dis->hwndItem, c)) return;
    InstallPal p = GetPal(st);

    wchar_t text[512]{};
    GetWindowTextW(dis->hwndItem, text, ARRAYSIZE(text));
    SetBkMode(c.dc, TRANSPARENT);
    RECT rc{ 0, 0, c.w, c.h };
    if (dis->hwndItem == st->hStatusLabel)
    {
        SelectObject(c.dc, st->fontSmall);
        SetTextColor(c.dc, st->lastError ? p.error : (st->finished ? p.success : p.muted));
        DrawTextW(c.dc, text, -1, &rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    else
    {
        SelectObject(c.dc, st->fontSection);
        SetTextColor(c.dc, p.text);
        DrawTextW(c.dc, text, -1, &rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
    c.Present(dis->hDC, 0, 0);
}

void PaintInstallerWindow(HDC dc, InstallerState* st)
{
    const glassui::DibCanvas& bg = EnsureBackground(st);
    if (!bg.px) return;
    bg.Present(dc, 0, 0);
}

void BrowseForInstallDir(InstallerState* st)
{
    HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    bool comInit = SUCCEEDED(comHr);

    ComPtr<IFileOpenDialog> dlg;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg))))
    {
        DWORD opts = 0;
        dlg->GetOptions(&opts);
        dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
        dlg->SetTitle(L"选择 TranslucentWindowsNew 安装目录");

        wchar_t curBuf[1024]{};
        GetWindowTextW(st->hPathEdit, curBuf, ARRAYSIZE(curBuf));
        if (curBuf[0] != L'\0')
        {
            ComPtr<IShellItem> folderItem;
            if (SUCCEEDED(SHCreateItemFromParsingName(curBuf, nullptr, IID_PPV_ARGS(&folderItem))))
            {
                dlg->SetFolder(folderItem.Get());
            }
        }

        if (SUCCEEDED(dlg->Show(st->hwnd)))
        {
            ComPtr<IShellItem> res;
            if (SUCCEEDED(dlg->GetResult(&res)))
            {
                PWSTR path = nullptr;
                if (SUCCEEDED(res->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path)
                {
                    std::wstring chosen = TrimTrailingSlash(path);
                    CoTaskMemFree(path);
                    size_t slashPos = chosen.find_last_of(L"\\/");
                    std::wstring baseName = (slashPos == std::wstring::npos) ? chosen : chosen.substr(slashPos + 1);
                    if (_wcsicmp(baseName.c_str(), kAppName) != 0)
                    {
                        SetWindowTextW(st->hPathEdit, JoinPath(chosen, kAppName).c_str());
                    }
                    else
                    {
                        SetWindowTextW(st->hPathEdit, chosen.c_str());
                    }
                }
            }
        }
    }
    if (comInit) CoUninitialize();
}

void SetControlsEnabled(InstallerState* st, bool enabled)
{
    EnableWindow(st->hPathEdit, enabled);
    EnableWindow(st->hBrowseBtn, enabled);
    EnableWindow(st->hChkDesktop, enabled);
    EnableWindow(st->hChkStartMenu, enabled);
    EnableWindow(st->hChkAutostart, enabled);
    EnableWindow(st->hChkLaunch, enabled);
    EnableWindow(st->hInstallBtn, enabled);
}

void StartGuiInstall(InstallerState* st)
{
    if (st->installing) return;
    if (st->finished)
    {
        DestroyWindow(st->hwnd);
        return;
    }

    wchar_t dirBuf[1024]{};
    GetWindowTextW(st->hPathEdit, dirBuf, ARRAYSIZE(dirBuf));
    std::wstring dir = TrimTrailingSlash(dirBuf);
    if (dir.empty())
    {
        st->lastError = true;
        st->statusText = L"请输入有效的安装路径。";
        SetWindowTextW(st->hStatusLabel, st->statusText.c_str());
        InvalidateRect(st->hStatusLabel, nullptr, FALSE);
        return;
    }

    InstallConfig cfg;
    cfg.installDir = dir;
    cfg.shortcutDir = st->cli.shortcutDir;
    cfg.createDesktop = st->visChkDesktop.checked;
    cfg.createStartMenu = st->visChkStartMenu.checked;
    cfg.autostart = st->visChkAutostart.checked;
    cfg.launchAfter = st->visChkLaunch.checked && !st->cli.noLaunch;

    st->installing = true;
    st->lastError = false;
    SetControlsEnabled(st, false);
    EnableWindow(st->hCancelBtn, FALSE);

    if (st->worker.joinable()) st->worker.join();
    HWND hwnd = st->hwnd;
    st->worker = std::thread([hwnd, cfg]()
    {
        std::wstring err;
        bool ok = RunInstall(
            cfg,
            [hwnd](int pct, const std::wstring& msg)
            {
                auto* textCopy = new std::wstring(msg);
                PostMessageW(hwnd, WM_APP_PROGRESS, static_cast<WPARAM>(pct), reinterpret_cast<LPARAM>(textCopy));
            },
            err);

        auto* errCopy = new std::wstring(err);
        auto* dirCopy = new std::wstring(cfg.installDir);
        if (ok && cfg.launchAfter)
        {
            LaunchInstalledUi(cfg.installDir);
        }
        PostMessageW(hwnd, WM_APP_DONE, ok ? 1 : 0,
                     reinterpret_cast<LPARAM>(new std::pair<std::wstring*, std::wstring*>(errCopy, dirCopy)));
    });
}

LRESULT CALLBACK InstallerWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    auto* st = reinterpret_cast<InstallerState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    switch (msg)
    {
    case WM_CREATE:
    {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        st = static_cast<InstallerState*>(cs->lpCreateParams);
        st->hwnd = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

        st->dpi = GetDpiForWindow(hwnd);
        if (st->dpi == 0) st->dpi = 96;

        st->brBg = CreateSolidBrush(kColBg);
        st->brCard = CreateSolidBrush(kColCard);
        st->brInput = CreateSolidBrush(kColInputBg);
        st->isLight = glassui::SystemUsesLightTheme();
        RebuildResourcesForDpi(st);
        ApplyWindowThemeAttributes(hwnd, st->isLight);

        HINSTANCE hInst = GetModuleHandleW(nullptr);
        st->hPathTitle = CreateWindowExW(0, L"STATIC", L"安装位置", WS_CHILD | WS_VISIBLE | SS_OWNERDRAW,
                                         0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdPathTitle)), hInst, nullptr);
        std::wstring initDir = st->cli.hasDir ? NormalizeFullPath(st->cli.dir) : DefaultInstallDir();
        st->hPathEdit = CreateWindowExW(0, L"EDIT", initDir.c_str(),
                                        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                        0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdPathEdit)), hInst, nullptr);
        st->hBrowseBtn = CreateWindowExW(0, L"BUTTON", L"浏览...",
                                         WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                         0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdBrowseBtn)), hInst, nullptr);

        st->hOptsTitle = CreateWindowExW(0, L"STATIC", L"安装选项", WS_CHILD | WS_VISIBLE | SS_OWNERDRAW,
                                         0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdOptsTitle)), hInst, nullptr);

        st->visChkDesktop = {false, false, true, true, false};
        st->visChkStartMenu = {false, false, true, true, false};
        st->visChkAutostart = {false, false, true, st->cli.autostart, false};
        st->visChkLaunch = {false, false, true, !st->cli.noLaunch, false};
        st->visBrowse = {true, false, false, false, false};
        st->visCancel = {true, false, false, false, false};
        st->visInstall = {true, true, false, false, false};

        st->hChkDesktop = CreateWindowExW(0, L"BUTTON", L"创建桌面快捷方式",
                                          WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                          0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdChkDesktop)), hInst, nullptr);
        st->hChkStartMenu = CreateWindowExW(0, L"BUTTON", L"创建开始菜单快捷方式",
                                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                            0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdChkStartMenu)), hInst, nullptr);
        st->hChkAutostart = CreateWindowExW(0, L"BUTTON", L"开机自动启动 (随 Windows 启动)",
                                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                            0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdChkAutostart)), hInst, nullptr);
        st->hChkLaunch = CreateWindowExW(0, L"BUTTON", L"安装完成后自动打开软件界面",
                                         WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                         0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdChkLaunch)), hInst, nullptr);

        st->hStatusLabel = CreateWindowExW(0, L"STATIC", st->statusText.c_str(), WS_CHILD | WS_VISIBLE | SS_OWNERDRAW,
                                           0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdStatusLabel)), hInst, nullptr);
        st->hProgress = CreateWindowExW(0, PROGRESS_CLASSW, nullptr, WS_CHILD | WS_VISIBLE | PBS_SMOOTH,
                                        0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdProgress)), hInst, nullptr);
        SetWindowTheme(st->hProgress, L"", L"");
        SetWindowLongPtrW(st->hProgress, GWL_EXSTYLE, GetWindowLongPtrW(st->hProgress, GWL_EXSTYLE) & ~(WS_EX_STATICEDGE | WS_EX_CLIENTEDGE));
        SetWindowLongPtrW(st->hProgress, GWL_STYLE, GetWindowLongPtrW(st->hProgress, GWL_STYLE) & ~WS_BORDER);
        SendMessageW(st->hProgress, PBM_SETRANGE, 0, MAKELPARAM(0, 100));
        SendMessageW(st->hProgress, PBM_SETBKCOLOR, 0, static_cast<LPARAM>(kColInputBg));
        SendMessageW(st->hProgress, PBM_SETBARCOLOR, 0, static_cast<LPARAM>(kColAccent));

        st->hCancelBtn = CreateWindowExW(0, L"BUTTON", L"取消",
                                         WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                         0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdCancelBtn)), hInst, nullptr);
        st->hInstallBtn = CreateWindowExW(0, L"BUTTON", L"开始安装",
                                          WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                          0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdInstallBtn)), hInst, nullptr);

        SetWindowSubclass(st->hBrowseBtn, HoverSubclassProc, 1, reinterpret_cast<DWORD_PTR>(&st->visBrowse));
        SetWindowSubclass(st->hChkDesktop, HoverSubclassProc, 1, reinterpret_cast<DWORD_PTR>(&st->visChkDesktop));
        SetWindowSubclass(st->hChkStartMenu, HoverSubclassProc, 1, reinterpret_cast<DWORD_PTR>(&st->visChkStartMenu));
        SetWindowSubclass(st->hChkAutostart, HoverSubclassProc, 1, reinterpret_cast<DWORD_PTR>(&st->visChkAutostart));
        SetWindowSubclass(st->hChkLaunch, HoverSubclassProc, 1, reinterpret_cast<DWORD_PTR>(&st->visChkLaunch));
        SetWindowSubclass(st->hCancelBtn, HoverSubclassProc, 1, reinterpret_cast<DWORD_PTR>(&st->visCancel));
        SetWindowSubclass(st->hInstallBtn, HoverSubclassProc, 1, reinterpret_cast<DWORD_PTR>(&st->visInstall));
        SetWindowSubclass(st->hProgress, ProgressPaintSubclassProc, 1, reinterpret_cast<DWORD_PTR>(st));

        LayoutControls(st);

        if (st->cli.hasCapture)
        {
            PostMessageW(hwnd, WM_APP_CAPTURE_NOW, 0, 0);
        }
        return 0;
    }

    case WM_DPICHANGED:
    {
        if (!st) break;
        st->dpi = HIWORD(wp);
        RebuildResourcesForDpi(st);
        const RECT* suggested = reinterpret_cast<const RECT*>(lp);
        SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
                     suggested->right - suggested->left, suggested->bottom - suggested->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        LayoutControls(st);
        st->bgDirty = true;
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_PRINTCLIENT:
    {
        if (!st) break;
        PaintInstallerWindow(reinterpret_cast<HDC>(wp), st);
        return 0;
    }

    case WM_PAINT:
    {
        if (!st) break;
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc{};
        GetClientRect(hwnd, &rc);
        int w = rc.right - rc.left;
        int h = rc.bottom - rc.top;
        if (w > 0 && h > 0)
        {
            PaintInstallerWindow(dc, st);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_CTLCOLORSTATIC:
    {
        if (!st) break;
        HDC hdc = reinterpret_cast<HDC>(wp);
        HWND ctrl = reinterpret_cast<HWND>(lp);
        if (ctrl == st->hStatusLabel)
        {
            SetBkColor(hdc, kColBg);
            SetTextColor(hdc, st->lastError ? kColError : (st->finished ? kColSuccess : kColMuted));
            return reinterpret_cast<LRESULT>(st->brBg);
        }
        SetBkColor(hdc, kColCard);
        SetTextColor(hdc, kColText);
        return reinterpret_cast<LRESULT>(st->brCard);
    }

    case WM_CTLCOLOREDIT:
    {
        if (!st) break;
        HDC hdc = reinterpret_cast<HDC>(wp);
        SetBkColor(hdc, st->editBg);
        SetTextColor(hdc, GetPal(st).text);
        return reinterpret_cast<LRESULT>(st->brInput);
    }

    case WM_DRAWITEM:
    {
        if (!st) break;
        const auto* dis = reinterpret_cast<const DRAWITEMSTRUCT*>(lp);
        if (dis->CtlType == ODT_STATIC)
        {
            DrawOwnerStatic(dis, st);
            return TRUE;
        }
        switch (dis->CtlID)
        {
        case kIdBrowseBtn:
            DrawOwnerButton(dis, st, &st->visBrowse);
            return TRUE;
        case kIdCancelBtn:
            DrawOwnerButton(dis, st, &st->visCancel);
            return TRUE;
        case kIdInstallBtn:
            DrawOwnerButton(dis, st, &st->visInstall);
            return TRUE;
        case kIdChkDesktop:
            DrawOwnerCheckbox(dis, st, &st->visChkDesktop);
            return TRUE;
        case kIdChkStartMenu:
            DrawOwnerCheckbox(dis, st, &st->visChkStartMenu);
            return TRUE;
        case kIdChkAutostart:
            DrawOwnerCheckbox(dis, st, &st->visChkAutostart);
            return TRUE;
        case kIdChkLaunch:
            DrawOwnerCheckbox(dis, st, &st->visChkLaunch);
            return TRUE;
        default:
            break;
        }
        break;
    }

    case WM_COMMAND:
    {
        if (!st) break;
        int id = LOWORD(wp);
        int code = HIWORD(wp);
        if (code == BN_CLICKED)
        {
            switch (id)
            {
            case kIdBrowseBtn:
                BrowseForInstallDir(st);
                return 0;
            case kIdChkDesktop:
                st->visChkDesktop.checked = !st->visChkDesktop.checked;
                InvalidateRect(st->hChkDesktop, nullptr, FALSE);
                return 0;
            case kIdChkStartMenu:
                st->visChkStartMenu.checked = !st->visChkStartMenu.checked;
                InvalidateRect(st->hChkStartMenu, nullptr, FALSE);
                return 0;
            case kIdChkAutostart:
                st->visChkAutostart.checked = !st->visChkAutostart.checked;
                InvalidateRect(st->hChkAutostart, nullptr, FALSE);
                return 0;
            case kIdChkLaunch:
                st->visChkLaunch.checked = !st->visChkLaunch.checked;
                InvalidateRect(st->hChkLaunch, nullptr, FALSE);
                return 0;
            case kIdCancelBtn:
                if (!st->installing) DestroyWindow(hwnd);
                return 0;
            case kIdInstallBtn:
                StartGuiInstall(st);
                return 0;
            default:
                break;
            }
        }
        break;
    }

    case WM_APP_PROGRESS:
    {
        if (!st) break;
        auto* msgStr = reinterpret_cast<std::wstring*>(lp);
        if (msgStr)
        {
            st->statusText = *msgStr;
            delete msgStr;
            SetWindowTextW(st->hStatusLabel, st->statusText.c_str());
            InvalidateRect(st->hStatusLabel, nullptr, FALSE);
        }
        SendMessageW(st->hProgress, PBM_SETPOS, wp, 0);
        InvalidateRect(st->hProgress, nullptr, FALSE);
        return 0;
    }

    case WM_APP_DONE:
    {
        if (!st) break;
        auto* payload = reinterpret_cast<std::pair<std::wstring*, std::wstring*>*>(lp);
        std::wstring err;
        if (payload)
        {
            if (payload->first)
            {
                err = *payload->first;
                delete payload->first;
            }
            delete payload->second;
            delete payload;
        }
        if (st->worker.joinable()) st->worker.join();
        st->installing = false;

        if (wp != 0)
        {
            bool shouldLaunch = st->visChkLaunch.checked && !st->cli.noLaunch;
            if (shouldLaunch)
            {
                DestroyWindow(hwnd);
                return 0;
            }
            st->finished = true;
            st->lastError = false;
            st->statusText = L"安装完成！点击“完成”关闭向导。";
            SetWindowTextW(st->hStatusLabel, st->statusText.c_str());
            InvalidateRect(st->hStatusLabel, nullptr, FALSE);
            SendMessageW(st->hProgress, PBM_SETPOS, 100, 0);
            InvalidateRect(st->hProgress, nullptr, FALSE);
            SetWindowTextW(st->hInstallBtn, L"完成");
            EnableWindow(st->hInstallBtn, TRUE);
            EnableWindow(st->hCancelBtn, FALSE);
        }
        else
        {
            st->lastError = true;
            st->statusText = err.empty() ? L"安装失败。" : err;
            SetWindowTextW(st->hStatusLabel, st->statusText.c_str());
            InvalidateRect(st->hStatusLabel, nullptr, FALSE);
            SetControlsEnabled(st, true);
            EnableWindow(st->hCancelBtn, TRUE);
            MessageBoxW(hwnd, st->statusText.c_str(), L"安装失败", MB_OK | MB_ICONERROR);
        }
        return 0;
    }

    case WM_APP_CAPTURE_NOW:
    {
        if (!st) break;
        UpdateWindow(hwnd);
        RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
        Sleep(120);
        bool ok = CaptureWindowToPng(hwnd, st->cli.capturePath);
        st->lastError = !ok;
        DestroyWindow(hwnd);
        return 0;
    }

    case WM_CLOSE:
        if (st && st->installing) return 0;
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        if (st)
        {
            if (st->worker.joinable()) st->worker.join();
            DestroyFonts(st);
            if (st->headerIcon)
            {
                DestroyIcon(st->headerIcon);
                st->headerIcon = nullptr;
            }
            if (st->brBg) DeleteObject(st->brBg);
            if (st->brCard) DeleteObject(st->brCard);
            if (st->brInput) DeleteObject(st->brInput);
        }
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(hwnd, msg, wp, lp);
}

CliOptions ParseCli()
{
    CliOptions opts;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return opts;

    auto matchPrefix = [](const wchar_t* arg, const wchar_t* prefix, std::wstring& outVal) -> bool
    {
        size_t len = wcslen(prefix);
        if (_wcsnicmp(arg, prefix, len) == 0 && arg[len] == L'=')
        {
            outVal = arg + len + 1;
            return true;
        }
        return false;
    };

    for (int i = 1; i < argc; ++i)
    {
        std::wstring val;
        if (_wcsicmp(argv[i], L"--silent") == 0)
        {
            opts.silent = true;
        }
        else if (_wcsicmp(argv[i], L"--uninstall") == 0)
        {
            opts.uninstall = true;
        }
        else if (_wcsicmp(argv[i], L"--autostart") == 0)
        {
            opts.autostart = true;
        }
        else if (_wcsicmp(argv[i], L"--no-launch") == 0)
        {
            opts.noLaunch = true;
        }
        else if (_wcsicmp(argv[i], L"--force-clean-run") == 0)
        {
            opts.forceCleanRun = true;
        }
        else if (_wcsicmp(argv[i], L"--dir") == 0 && i + 1 < argc)
        {
            opts.hasDir = true;
            opts.dir = argv[++i];
        }
        else if (matchPrefix(argv[i], L"--dir", val))
        {
            opts.hasDir = true;
            opts.dir = val;
        }
        else if (_wcsicmp(argv[i], L"--shortcut-dir") == 0 && i + 1 < argc)
        {
            opts.hasShortcutDir = true;
            opts.shortcutDir = argv[++i];
        }
        else if (matchPrefix(argv[i], L"--shortcut-dir", val))
        {
            opts.hasShortcutDir = true;
            opts.shortcutDir = val;
        }
        else if (_wcsicmp(argv[i], L"--capture-installer") == 0 && i + 1 < argc)
        {
            opts.hasCapture = true;
            opts.capturePath = argv[++i];
        }
        else if (matchPrefix(argv[i], L"--capture-installer", val))
        {
            opts.hasCapture = true;
            opts.capturePath = val;
        }
    }

    LocalFree(argv);
    return opts;
}

int RunSilentInstall(const CliOptions& cli)
{
    InstallConfig cfg;
    cfg.installDir = cli.hasDir ? NormalizeFullPath(cli.dir) : DefaultInstallDir();
    cfg.shortcutDir = cli.shortcutDir;
    cfg.createDesktop = true;
    cfg.createStartMenu = true;
    cfg.autostart = cli.autostart;
    cfg.launchAfter = !cli.noLaunch;

    std::wstring err;
    if (!RunInstall(cfg, nullptr, err))
    {
        return 1;
    }
    if (cfg.launchAfter)
    {
        LaunchInstalledUi(cfg.installDir);
    }
    return 0;
}
} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow)
{
    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);

    CliOptions cli = ParseCli();
    if (cli.uninstall)
    {
        return RunUninstall(cli);
    }
    if (cli.silent)
    {
        return RunSilentInstall(cli);
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = InstallerWndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = static_cast<HICON>(LoadImageW(hInstance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR));
    wc.hIconSm = static_cast<HICON>(LoadImageW(hInstance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR));
    wc.lpszClassName = kInstallerClass;

    if (!RegisterClassExW(&wc)) return 1;

    UINT sysDpi = GetDpiForSystem();
    if (sysDpi == 0) sysDpi = 96;

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    RECT winRc{0, 0, ScaleDpi(kClientW, sysDpi), ScaleDpi(kClientH, sysDpi)};
    AdjustWindowRectExForDpi(&winRc, style, FALSE, 0, sysDpi);

    int winW = winRc.right - winRc.left;
    int winH = winRc.bottom - winRc.top;

    RECT workArea{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0);
    int posX = workArea.left + ((workArea.right - workArea.left) - winW) / 2;
    int posY = workArea.top + ((workArea.bottom - workArea.top) - winH) / 2;

    InstallerState state;
    state.cli = cli;

    HWND hwnd = CreateWindowExW(
        0, kInstallerClass, L"TranslucentWindowsNew 安装向导", style,
        posX, posY, winW, winH, nullptr, nullptr, hInstance, &state);
    if (!hwnd) return 1;

    ShowWindow(hwnd, cli.hasCapture ? SW_SHOWNORMAL : nCmdShow);
    UpdateWindow(hwnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        if (!IsDialogMessageW(hwnd, &msg))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    if (cli.hasCapture && state.lastError)
    {
        return 1;
    }
    return 0;
}
