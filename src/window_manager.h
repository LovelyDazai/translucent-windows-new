#pragma once
#include "config.h"
#include "glass_compositor.h"

#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace tw
{
struct ManagedWindow
{
    HWND hwnd = nullptr;
    DWORD pid = 0;
    std::string proc;
    std::string cls;
    std::string title;

    ResolvedRulePolicy policy;
    WindowTheme theme = WindowTheme::Dark;
    bool isBehind = false;

    bool addedLayered = false;
    int origAlpha = -1;
    int curAlpha = 255;

    RECT lastRaw{};
    RECT lastVis{};
    bool lastMaximized = false;
    bool focused = false;
    bool promotedTopmostForFg = false;
    int zFailStreak = 0;
    DWORD attachedTick = 0;
    DWORD lastThemeCheckTick = 0;

    std::unique_ptr<PaneVisualTree> pane;
};

struct WindowListItem
{
    HWND hwnd = nullptr;
    DWORD pid = 0;
    std::string proc;
    std::string cls;
    std::string title;
    bool elevated = false;
    std::string verdict; // "dwm_shared" | "behind(light)" | "behind(dark)" | "ignored" | "skipped_elevated"
    std::string reason;
};

struct ManagerStats
{
    size_t totalManaged = 0;
    size_t dwmSharedCount = 0;
    size_t dwmSharedDarkCount = 0;
    size_t dwmSharedLightCount = 0;
    size_t behindLightCount = 0;
    size_t behindDarkCount = 0;
    size_t elevatedSkipped = 0;
    size_t zRetries = 0;
    bool liveWallpaper = false;
    bool dwmSharedSupported = false;
};

class WindowManager
{
public:
    explicit WindowManager(const AppConfig& cfg);
    ~WindowManager();

    bool Start();
    void Shutdown();

    void Sweep();
    void FrameTick();
    void SetPaused(bool paused);
    bool IsPaused() const { return paused_; }
    void ReloadConfig(const AppConfig& cfg);
    void RefreshWallpaper();
    void ReevaluateThemes(bool allWindows);

    ManagerStats Stats() const;
    std::vector<WindowListItem> ListWindows() const;
    std::string BuildSmokeJson(int durationMs) const;

    bool IsPaneBehindTarget(HWND target) const;
    bool IsPaneInFrontOfTarget(HWND target) const;
    HWND GetPaneHwnd(HWND target) const;
    bool IsPaneLight(HWND target) const;
    bool IsPaneDwmShared(HWND target) const;
    RECT GetPaneRectForTarget(HWND target) const;
    RECT GetThumbnailDestRect(HWND target) const;
    HRESULT GetLastThumbnailHr(HWND target) const;
    bool IsPaneTopmost(HWND target) const;
    bool IsPaneKeyingEffectAttached(HWND target) const;
    size_t UnexpectedDetachCount() const { return unexpectedDetachCount_; }
    bool TestCaptureWallpaperWindow(HWND hwnd, bool& outRenderedNewFrame)
    {
        return compositor_.TestCaptureWallpaperWindow(hwnd, outRenderedNewFrame);
    }

    static int RestoreFromJournal();

    static void CALLBACK WinEventProc(
        HWINEVENTHOOK hook,
        DWORD event,
        HWND hwnd,
        LONG idObject,
        LONG idChild,
        DWORD idEventThread,
        DWORD dwmsEventTime);

private:
    AppConfig cfg_;
    GlassCompositor compositor_;
    bool running_ = false;
    bool paused_ = false;
    bool selfElevated_ = false;
    bool restacking_ = false;
    bool inMoveSize_ = false;
    DWORD selfPid_ = 0;

    std::wstring journalPath_;
    HWINEVENTHOOK hookObjRange_ = nullptr;
    HWINEVENTHOOK hookFg_ = nullptr;
    HWINEVENTHOOK hookMoveSize_ = nullptr;

    std::unordered_map<HWND, ManagedWindow> managed_;
    std::unordered_set<HWND> paneHwnds_;
    std::unordered_map<HWND, DWORD> retryAfterTick_;
    std::unordered_set<DWORD> elevatedLoggedPids_;

    size_t elevatedSkippedCount_ = 0;
    size_t zRetryCount_ = 0;
    size_t unexpectedDetachCount_ = 0;

    static WindowManager* s_instance_;

    bool IsEligibleWindow(HWND hwnd, std::string* outReason = nullptr) const;
    bool IsWindowFullscreen(HWND hwnd) const;
    bool HasAnyLightPane() const;

    void Attach(HWND hwnd);
    void Detach(HWND hwnd, bool restoreTargetAlpha = true);
    void DetachAll();

    void SyncGeometry(ManagedWindow& m, bool force);
    void SyncFocusStyles(HWND fgRoot);
    void ApplyBehindAlpha(ManagedWindow& m, int alpha);
    void RestoreBehindAlpha(ManagedWindow& m);
    void WriteJournal();

    bool IsNonOccluding(HWND p, HWND ignorePane, HWND target) const;
    bool IsBehind(HWND pane, HWND target) const;
    bool IsInFront(HWND pane, HWND target) const;
    HWND FindVisibleOwnedPopup(HWND target, HWND ignorePane) const;
    HWND FindInsertAfterForFront(HWND pane, HWND target) const;
    HWND FindLowestTopmostWindow(HWND ignorePane) const;
    bool NeedsDemotion(const ManagedWindow& m, HWND fgRoot) const;
    bool PlacePane(ManagedWindow& m, const RECT& visRect, bool forceShow);
    void RestackAll(HWND priority1, HWND priority2);
};
} // namespace tw
