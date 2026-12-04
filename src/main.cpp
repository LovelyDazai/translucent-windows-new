#include "autostart.h"
#include "common.h"
#include "config.h"
#include "config_writer.h"
#include "resource.h"
#include "settings_ui.h"
#include "window_manager.h"

#include <objbase.h>
#include <shellapi.h>

#include <cstdio>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

namespace
{
constexpr UINT kTrayIconId = 1;
constexpr UINT kWmTray = WM_USER + 101;
constexpr UINT_PTR kTimerFrame = 1;
constexpr UINT_PTR kTimerSweep = 2;
constexpr UINT_PTR kTimerConfig = 3;
constexpr UINT_PTR kTimerThemeReeval = 4;
constexpr int kHotkeyPause = 1;
constexpr int kHotkeyQuit = 2;

enum MenuId : UINT
{
    kMenuOpenUi = 1000,
    kMenuPause = 1001,
    kMenuRefreshWall = 1002,
    kMenuReload = 1003,
    kMenuOpenConfig = 1004,
    kMenuOpenLog = 1005,
    kMenuRunAsAdmin = 1006,
    kMenuExit = 1007,
    kMenuAutostart = 1008,
};

struct AppContext
{
    std::wstring configPath;
    std::wstring logPath;
    tw::AppConfig cfg;
    std::unique_ptr<tw::WindowManager> manager;
    std::unique_ptr<tw::SettingsWindow> settingsUi;
    uint64_t configModTime = 0;
    NOTIFYICONDATAW nid{};
    HICON trayIcon = nullptr;
    UINT wmTaskbarCreated = 0;
    UINT wmShowUi = 0;
    bool trayAdded = false;
    HANDLE singleInstanceMutex = nullptr;
};

AppContext* g_app = nullptr;

void UpdateTrayTooltip(AppContext* app)
{
    if (!app || !app->trayAdded || !app->manager) return;
    auto st = app->manager->Stats();
    wchar_t tip[128]{};
    swprintf_s(tip, L"TranslucentWindowsNew (%s) - 深色:%zu 浅色:%zu",
               app->manager->IsPaused() ? L"已暂停" : L"运行中",
               st.dwmSharedDarkCount + st.behindDarkCount,
               st.dwmSharedLightCount + st.behindLightCount);
    wcsncpy_s(app->nid.szTip, tip, _TRUNCATE);
    app->nid.uFlags = NIF_TIP;
    Shell_NotifyIconW(NIM_MODIFY, &app->nid);
}

void AddTrayIcon(HWND hwnd, AppContext* app)
{
    if (!app->trayIcon)
    {
        app->trayIcon = static_cast<HICON>(LoadImageW(
            GetModuleHandleW(nullptr),
            MAKEINTRESOURCEW(IDI_APP_ICON),
            IMAGE_ICON,
            GetSystemMetrics(SM_CXSMICON),
            GetSystemMetrics(SM_CYSMICON),
            LR_DEFAULTCOLOR));
    }
    app->nid = {};
    app->nid.cbSize = sizeof(app->nid);
    app->nid.hWnd = hwnd;
    app->nid.uID = kTrayIconId;
    app->nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    app->nid.uCallbackMessage = kWmTray;
    app->nid.hIcon = app->trayIcon ? app->trayIcon : LoadIconW(nullptr, MAKEINTRESOURCEW(32512));
    wcsncpy_s(app->nid.szTip, L"TranslucentWindowsNew (混合 GPU 垫片)", _TRUNCATE);
    app->trayAdded = (Shell_NotifyIconW(NIM_ADD, &app->nid) != FALSE);
    UpdateTrayTooltip(app);
}

void RemoveTrayIcon(AppContext* app)
{
    if (app && app->trayAdded)
    {
        Shell_NotifyIconW(NIM_DELETE, &app->nid);
        app->trayAdded = false;
    }
}

void ShowTrayMenu(HWND hwnd, AppContext* app)
{
    HMENU menu = CreatePopupMenu();
    if (!menu) return;

    auto st = app->manager->Stats();
    wchar_t statusLine[180]{};
    swprintf_s(statusLine, L"[%s%s] 深色:%zu  浅色:%zu  动态壁纸:%s",
               app->manager->IsPaused() ? L"已暂停" : L"运行中",
               tw::IsCurrentProcessElevated() ? L" | 管理员" : L" | 普通权限",
               st.dwmSharedDarkCount + st.behindDarkCount,
               st.dwmSharedLightCount + st.behindLightCount,
               st.liveWallpaper ? L"开" : L"关");
    AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, statusLine);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kMenuOpenUi, L"打开控制中心");
    SetMenuDefaultItem(menu, kMenuOpenUi, FALSE);
    AppendMenuW(menu, MF_STRING | (tw::IsAutostartEnabled() ? MF_CHECKED : MF_UNCHECKED), kMenuAutostart, L"开机自动启动");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kMenuPause,
                app->manager->IsPaused() ? L"恢复毛玻璃 (Ctrl+Alt+Shift+P)" : L"暂停并还原 (Ctrl+Alt+Shift+P)");
    AppendMenuW(menu, MF_STRING, kMenuRefreshWall, L"刷新壁纸纹理");
    AppendMenuW(menu, MF_STRING, kMenuReload, L"重载 config.yaml");
    AppendMenuW(menu, MF_STRING, kMenuOpenConfig, L"打开 config.yaml");
    AppendMenuW(menu, MF_STRING, kMenuOpenLog, L"打开运行日志");
    if (!tw::IsCurrentProcessElevated())
    {
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, kMenuRunAsAdmin, L"以管理员权限重启 (支持 ProcessHacker 等)");
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kMenuExit, L"退出并还原全部窗口 (Ctrl+Alt+Shift+Q)");

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, 0, hwnd, nullptr);
    PostMessageW(hwnd, WM_NULL, 0, 0);
    DestroyMenu(menu);
}

void ApplyConfigRuntime(HWND hwnd, AppContext* app, const tw::AppConfig& newCfg)
{
    app->cfg = newCfg;
    tw::FileModTime(app->configPath, app->configModTime);
    tw::Logger::Get().Configure(app->logPath, app->cfg.debugLog, false);
    for (const auto& w : app->cfg.warnings) tw::Logger::Get().Warn("Config: " + w);
    app->manager->ReloadConfig(app->cfg);
    SetTimer(hwnd, kTimerFrame, static_cast<UINT>(app->cfg.frameIntervalMs), nullptr);
    SetTimer(hwnd, kTimerSweep, static_cast<UINT>(app->cfg.pollIntervalMs), nullptr);
    UpdateTrayTooltip(app);
}

void ReloadFromDisk(HWND hwnd, AppContext* app)
{
    tw::AppConfig loaded = tw::AppConfig::Load(app->configPath);
    ApplyConfigRuntime(hwnd, app, loaded);
    if (app->settingsUi) app->settingsUi->SyncFromApp();
}

void RestartElevated(HWND hwnd, AppContext* app)
{
    std::wstring exe = tw::ExePath();
    std::wstring args = L"--config \"" + app->configPath + L"\" --show-ui";
    if (app->settingsUi) app->settingsUi->Hide();
    app->manager->Shutdown();
    RemoveTrayIcon(app);
    if (app->singleInstanceMutex)
    {
        CloseHandle(app->singleInstanceMutex);
        app->singleInstanceMutex = nullptr;
    }
    ShellExecuteW(nullptr, L"runas", exe.c_str(), args.c_str(), tw::ExeDir().c_str(), SW_SHOWNORMAL);
    DestroyWindow(hwnd);
}

LRESULT CALLBACK DaemonWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    AppContext* app = g_app;
    if (app && msg == app->wmTaskbarCreated && app->wmTaskbarCreated != 0)
    {
        AddTrayIcon(hwnd, app);
        return 0;
    }
    if (app && msg == app->wmShowUi && app->wmShowUi != 0)
    {
        if (app->settingsUi) app->settingsUi->ShowAndFocus();
        return 0;
    }

    switch (msg)
    {
    case WM_TIMER:
        if (!app) break;
        if (wParam == kTimerFrame)
        {
            app->manager->FrameTick();
        }
        else if (wParam == kTimerSweep)
        {
            if (!app->manager->IsPaused()) app->manager->Sweep();
            UpdateTrayTooltip(app);
        }
        else if (wParam == kTimerConfig)
        {
            uint64_t t = 0;
            if (tw::FileModTime(app->configPath, t) && t != app->configModTime)
            {
                tw::Logger::Get().Info("Detected config.yaml change; reloading.");
                ReloadFromDisk(hwnd, app);
            }
        }
        else if (wParam == kTimerThemeReeval)
        {
            KillTimer(hwnd, kTimerThemeReeval);
            if (app->cfg.keying.theme == tw::ThemePolicy::System)
            {
                tw::AppConfig nextCfg = app->cfg;
                tw::ApplyThemeSchemePreset(nextCfg, tw::ThemePolicy::System);
                tw::SaveConfigYaml(app->configPath, nextCfg, nullptr);
                ApplyConfigRuntime(hwnd, app, nextCfg);
                if (app->settingsUi) app->settingsUi->SyncFromApp();
            }
            else
            {
                app->manager->ReevaluateThemes(true);
                UpdateTrayTooltip(app);
                if (app->settingsUi) app->settingsUi->RefreshStats();
            }
        }
        return 0;

    case WM_SETTINGCHANGE:
        if (app && wParam == SPI_SETDESKWALLPAPER)
        {
            app->manager->RefreshWallpaper();
        }
        else if (app && lParam != 0 &&
                 _wcsicmp(reinterpret_cast<LPCWSTR>(lParam), L"ImmersiveColorSet") == 0)
        {
            SetTimer(hwnd, kTimerThemeReeval, 450, nullptr);
        }
        return 0;

    case WM_HOTKEY:
        if (!app) break;
        if (wParam == kHotkeyPause)
        {
            app->manager->SetPaused(!app->manager->IsPaused());
            UpdateTrayTooltip(app);
            if (app->settingsUi) app->settingsUi->RefreshStats();
        }
        else if (wParam == kHotkeyQuit)
        {
            DestroyWindow(hwnd);
        }
        return 0;

    case kWmTray:
        if (!app) break;
        if (lParam == WM_RBUTTONUP || lParam == WM_CONTEXTMENU)
        {
            ShowTrayMenu(hwnd, app);
        }
        else if (lParam == WM_LBUTTONUP || lParam == WM_LBUTTONDBLCLK)
        {
            if (app->settingsUi) app->settingsUi->ShowAndFocus();
        }
        return 0;

    case WM_COMMAND:
        if (!app) break;
        switch (LOWORD(wParam))
        {
        case kMenuOpenUi:
            if (app->settingsUi) app->settingsUi->ShowAndFocus();
            break;
        case kMenuAutostart:
        {
            bool next = !tw::IsAutostartEnabled();
            std::string err;
            if (!tw::SetAutostartEnabled(next, tw::ExePath(), app->configPath, &err))
            {
                tw::Logger::Get().Warn("Autostart toggle failed: " + err);
            }
            else if (app->settingsUi)
            {
                app->settingsUi->SyncFromApp();
            }
            break;
        }
        case kMenuPause:
            app->manager->SetPaused(!app->manager->IsPaused());
            UpdateTrayTooltip(app);
            if (app->settingsUi) app->settingsUi->RefreshStats();
            break;
        case kMenuRefreshWall:
            app->manager->RefreshWallpaper();
            break;
        case kMenuReload:
            ReloadFromDisk(hwnd, app);
            break;
        case kMenuOpenConfig:
            ShellExecuteW(nullptr, L"open", app->configPath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            break;
        case kMenuOpenLog:
            ShellExecuteW(nullptr, L"open", app->logPath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            break;
        case kMenuRunAsAdmin:
            RestartElevated(hwnd, app);
            break;
        case kMenuExit:
            DestroyWindow(hwnd);
            break;
        }
        return 0;

    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;

    case WM_ENDSESSION:
        if (wParam && app)
        {
            app->manager->Shutdown();
            RemoveTrayIcon(app);
        }
        return 0;

    case WM_DESTROY:
        if (app)
        {
            KillTimer(hwnd, kTimerFrame);
            KillTimer(hwnd, kTimerSweep);
            KillTimer(hwnd, kTimerConfig);
            KillTimer(hwnd, kTimerThemeReeval);
            UnregisterHotKey(hwnd, kHotkeyPause);
            UnregisterHotKey(hwnd, kHotkeyQuit);
            app->settingsUi.reset();
            app->manager->Shutdown();
            RemoveTrayIcon(app);
            if (app->trayIcon)
            {
                DestroyIcon(app->trayIcon);
                app->trayIcon = nullptr;
            }
        }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

std::wstring ResolveDefaultConfigPath()
{
    std::wstring exeDir = tw::ExeDir();
    std::wstring beside = tw::JoinPath(exeDir, L"config.yaml");
    if (GetFileAttributesW(beside.c_str()) != INVALID_FILE_ATTRIBUTES) return beside;
    std::wstring parent = tw::JoinPath(tw::DirName(exeDir), L"config.yaml");
    if (GetFileAttributesW(parent.c_str()) != INVALID_FILE_ATTRIBUTES) return parent;
    return beside;
}

void PrintUtf8(const std::string& s)
{
    if (GetStdHandle(STD_OUTPUT_HANDLE) == nullptr || GetFileType(GetStdHandle(STD_OUTPUT_HANDLE)) == FILE_TYPE_UNKNOWN)
    {
        if (AttachConsole(ATTACH_PARENT_PROCESS))
        {
            FILE* fOut = nullptr;
            freopen_s(&fOut, "CONOUT$", "w", stdout);
        }
    }
    std::fwrite(s.data(), 1, s.size(), stdout);
    std::fflush(stdout);
}

int RunCaptureUiMode(HINSTANCE hInst, const tw::AppConfig& cfg, const std::wstring& configPath, const std::wstring& outPath)
{
    tw::SettingsUiCallbacks cb;
    cb.getConfig = [&]() { return cfg; };
    cb.getStats = []() { return tw::ManagerStats{}; };
    cb.isPaused = [&]() { return cfg.startPaused; };
    cb.getConfigPath = [&]() { return configPath; };

    tw::SettingsWindow ui(std::move(cb));
    if (!ui.Create(hInst))
    {
        PrintUtf8("Failed to create Settings UI window.\n");
        return 1;
    }

    ui.ShowAndFocus();
    UpdateWindow(ui.Handle());

    DWORD endTick = GetTickCount() + 250;
    while (static_cast<LONG>(GetTickCount() - endTick) < 0)
    {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        Sleep(16);
    }

    bool ok = tw::CaptureSettingsUiPng(ui.Handle(), outPath);
    if (!ok)
    {
        PrintUtf8("Failed to capture Settings UI PNG.\n");
        return 1;
    }
    PrintUtf8("Captured Settings UI to " + tw::WideToUtf8(outPath) + "\n");
    return 0;
}
} // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int)
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);

    bool modeList = false;
    bool modeSmoke = false;
    bool modeRestore = false;
    bool modeBackground = false;
    bool modeShowUi = false;
    bool modeAutostart = false;
    bool modeCaptureUi = false;
    std::wstring autostartArg;
    std::wstring captureOutPath;
    std::wstring captureThemeArg;
    int smokeMs = 1500;
    std::wstring smokeOutPath;
    std::wstring configPath = ResolveDefaultConfigPath();

    for (int i = 1; i < argc; ++i)
    {
        std::wstring a = argv[i];
        if (a == L"--list") modeList = true;
        else if (a == L"--restore") modeRestore = true;
        else if (a == L"--smoke") modeSmoke = true;
        else if (a == L"--background") modeBackground = true;
        else if (a == L"--show-ui") modeShowUi = true;
        else if (a == L"--autostart")
        {
            modeAutostart = true;
            if (i + 1 < argc) autostartArg = argv[++i];
        }
        else if (a == L"--capture-ui" && i + 1 < argc)
        {
            modeCaptureUi = true;
            captureOutPath = argv[++i];
        }
        else if (a == L"--capture-theme" && i + 1 < argc)
        {
            captureThemeArg = argv[++i];
        }
        else if (a == L"--ms" && i + 1 < argc) smokeMs = (std::max)(200, _wtoi(argv[++i]));
        else if (a == L"--out" && i + 1 < argc) smokeOutPath = argv[++i];
        else if (a == L"--config" && i + 1 < argc) configPath = argv[++i];
    }
    if (argv) LocalFree(argv);

    if (modeAutostart)
    {
        std::string argLow = tw::ToLowerAscii(tw::WideToUtf8(autostartArg));
        int rc = 0;
        if (argLow == "status")
        {
            std::wstring cmd;
            bool en = tw::IsAutostartEnabled(&cmd);
            PrintUtf8(std::string("autostart: ") + (en ? "enabled" : "disabled") +
                      (en ? (" (" + tw::WideToUtf8(cmd) + ")") : "") + "\n");
        }
        else if (argLow == "on")
        {
            std::string err;
            if (tw::SetAutostartEnabled(true, tw::ExePath(), configPath, &err))
            {
                PrintUtf8("autostart: enabled\n");
            }
            else
            {
                PrintUtf8("autostart error: " + err + "\n");
                rc = 1;
            }
        }
        else if (argLow == "off")
        {
            std::string err;
            if (tw::SetAutostartEnabled(false, tw::ExePath(), configPath, &err))
            {
                PrintUtf8("autostart: disabled\n");
            }
            else
            {
                PrintUtf8("autostart error: " + err + "\n");
                rc = 1;
            }
        }
        else
        {
            PrintUtf8("Usage: --autostart on|off|status\n");
            rc = 1;
        }
        CoUninitialize();
        return rc;
    }

    if (modeRestore)
    {
        int restored = tw::WindowManager::RestoreFromJournal();
        PrintUtf8("Restored " + std::to_string(restored) + " window(s) from journal.\n");
        CoUninitialize();
        return 0;
    }

    tw::AppConfig cfg = tw::AppConfig::Load(configPath);

    if (modeCaptureUi)
    {
        if (!captureThemeArg.empty())
        {
            std::string tl = tw::ToLowerAscii(tw::WideToUtf8(captureThemeArg));
            if (tl == "light") tw::ApplyThemeSchemePreset(cfg, tw::ThemePolicy::Light);
            else if (tl == "dark") tw::ApplyThemeSchemePreset(cfg, tw::ThemePolicy::Dark);
            else if (tl == "system") tw::ApplyThemeSchemePreset(cfg, tw::ThemePolicy::System);
        }
        int rc = RunCaptureUiMode(hInst, cfg, configPath, captureOutPath);
        CoUninitialize();
        return rc;
    }

    if (modeList)
    {
        tw::WindowManager mgr(cfg);
        auto list = mgr.ListWindows();
        std::string out = "HWND\tPID\tELEVATED\tVERDICT\tPROC\tCLASS\tREASON\n";
        for (const auto& w : list)
        {
            char line[512];
            std::snprintf(line, sizeof(line), "0x%llX\t%lu\t%s\t%s\t%s\t%s\t%s\n",
                          static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(w.hwnd)),
                          static_cast<unsigned long>(w.pid),
                          w.elevated ? "admin" : "user",
                          w.verdict.c_str(),
                          w.proc.c_str(),
                          w.cls.c_str(),
                          w.reason.c_str());
            out += line;
        }
        PrintUtf8(out);
        CoUninitialize();
        return 0;
    }

    std::wstring logDir = tw::DirName(configPath);
    std::wstring logPath = tw::JoinPath(logDir, L"translucent-new.log");
    tw::Logger::Get().Configure(logPath, cfg.debugLog || modeSmoke, false);

    int staleRestored = tw::WindowManager::RestoreFromJournal();
    if (staleRestored > 0)
    {
        tw::Logger::Get().Info("Recovered " + std::to_string(staleRestored) + " stale window(s) from journal.");
    }

    if (modeSmoke)
    {
        tw::WindowManager mgr(cfg);
        if (!mgr.Start())
        {
            CoUninitialize();
            return 2;
        }
        DWORD endTick = GetTickCount() + static_cast<DWORD>(smokeMs);
        while (static_cast<LONG>(GetTickCount() - endTick) < 0)
        {
            MSG msg{};
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
            {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            mgr.FrameTick();
            Sleep(16);
        }
        mgr.Sweep();
        std::string json = mgr.BuildSmokeJson(smokeMs);
        mgr.Shutdown();
        if (!smokeOutPath.empty())
        {
            std::ofstream out(smokeOutPath, std::ios::binary);
            if (out.is_open()) out.write(json.data(), static_cast<std::streamsize>(json.size()));
        }
        PrintUtf8(json);
        CoUninitialize();
        return 0;
    }

    UINT wmShowUi = RegisterWindowMessageW(L"TranslucentWindowsNew_ShowUI");
    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\TranslucentWindowsNew_SingleInstance");
    if (!mutex || GetLastError() == ERROR_ALREADY_EXISTS)
    {
        if (!modeBackground && wmShowUi != 0)
        {
            HWND existing = FindWindowW(L"TranslucentWindowsNew_Daemon", nullptr);
            if (existing) PostMessageW(existing, wmShowUi, 0, 0);
        }
        if (mutex) CloseHandle(mutex);
        CoUninitialize();
        return 0;
    }

    AppContext app;
    app.configPath = configPath;
    app.logPath = logPath;
    app.cfg = cfg;
    tw::FileModTime(configPath, app.configModTime);
    app.manager = std::make_unique<tw::WindowManager>(app.cfg);
    app.singleInstanceMutex = mutex;
    app.wmTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    app.wmShowUi = wmShowUi;
    g_app = &app;

    tw::Logger::Get().Info("Starting TranslucentWindowsNew (Hybrid GPU Pane Engine, elevated=" +
        std::string(tw::IsCurrentProcessElevated() ? "true" : "false") + ").");

    if (!app.manager->Start())
    {
        tw::Logger::Get().Warn("Failed to initialize GPU compositor.");
        CloseHandle(mutex);
        CoUninitialize();
        return 1;
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DaemonWndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"TranslucentWindowsNew_Daemon";
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(
        0, wc.lpszClassName, L"TranslucentWindowsNew", 0,
        0, 0, 0, 0, HWND_MESSAGE, nullptr, hInst, nullptr);

    tw::SettingsUiCallbacks uiCb;
    uiCb.getConfig = [&app]() { return app.cfg; };
    uiCb.getStats = [&app]() { return app.manager->Stats(); };
    uiCb.isPaused = [&app]() { return app.manager->IsPaused(); };
    uiCb.getConfigPath = [&app]() { return app.configPath; };
    uiCb.applyAndSaveConfig = [&app, hwnd](const tw::AppConfig& nextCfg, std::string* outErr) -> bool {
        if (!tw::SaveConfigYaml(app.configPath, nextCfg, outErr)) return false;
        ApplyConfigRuntime(hwnd, &app, nextCfg);
        return true;
    };
    uiCb.setPaused = [&app](bool paused) {
        app.manager->SetPaused(paused);
        UpdateTrayTooltip(&app);
    };
    uiCb.refreshWallpaper = [&app]() {
        app.manager->RefreshWallpaper();
    };
    uiCb.openConfigFile = [&app]() {
        ShellExecuteW(nullptr, L"open", app.configPath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    };
    uiCb.restartAsAdmin = [&app, hwnd]() {
        RestartElevated(hwnd, &app);
    };
    uiCb.exitApplication = [hwnd]() {
        PostMessageW(hwnd, WM_CLOSE, 0, 0);
    };

    app.settingsUi = std::make_unique<tw::SettingsWindow>(std::move(uiCb));
    app.settingsUi->Create(hInst);

    AddTrayIcon(hwnd, &app);
    RegisterHotKey(hwnd, kHotkeyPause, MOD_CONTROL | MOD_ALT | MOD_SHIFT, 'P');
    RegisterHotKey(hwnd, kHotkeyQuit, MOD_CONTROL | MOD_ALT | MOD_SHIFT, 'Q');

    SetTimer(hwnd, kTimerFrame, static_cast<UINT>(app.cfg.frameIntervalMs), nullptr);
    SetTimer(hwnd, kTimerSweep, static_cast<UINT>(app.cfg.pollIntervalMs), nullptr);
    SetTimer(hwnd, kTimerConfig, 1000, nullptr);

    if (modeShowUi || !modeBackground)
    {
        app.settingsUi->ShowAndFocus();
    }

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        HWND uiHwnd = app.settingsUi ? app.settingsUi->Handle() : nullptr;
        if (uiHwnd && IsWindowVisible(uiHwnd) && IsDialogMessageW(uiHwnd, &msg))
        {
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (app.singleInstanceMutex) CloseHandle(app.singleInstanceMutex);
    g_app = nullptr;
    CoUninitialize();
    return 0;
}
