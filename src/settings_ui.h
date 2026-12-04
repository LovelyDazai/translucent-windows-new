#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <functional>
#include <string>

#include "config.h"
#include "window_manager.h"

namespace tw
{
struct SettingsUiCallbacks
{
    std::function<AppConfig()> getConfig;
    std::function<ManagerStats()> getStats;
    std::function<bool()> isPaused;
    std::function<std::wstring()> getConfigPath;

    std::function<bool(const AppConfig&, std::string* outErr)> applyAndSaveConfig;
    std::function<void(bool paused)> setPaused;
    std::function<void()> refreshWallpaper;
    std::function<void()> openConfigFile;
    std::function<void()> restartAsAdmin;
    std::function<void()> exitApplication;
    std::function<void(bool enabled)> onAutostartChanged;
};

class SettingsWindow
{
public:
    explicit SettingsWindow(SettingsUiCallbacks callbacks);
    ~SettingsWindow();

    SettingsWindow(const SettingsWindow&) = delete;
    SettingsWindow& operator=(const SettingsWindow&) = delete;

    bool Create(HINSTANCE hInst);
    void ShowAndFocus();
    void Hide();
    void SyncFromApp();
    void RefreshStats();
    HWND Handle() const { return hwnd_; }

private:
    struct Impl;
    Impl* impl_ = nullptr;
    HWND hwnd_ = nullptr;
};

bool CaptureSettingsUiPng(HWND hwnd, const std::wstring& outPath);
} // namespace tw
