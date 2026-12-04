#include "window_manager.h"
#include "common.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace tw
{
WindowManager* WindowManager::s_instance_ = nullptr;

namespace
{
bool IsUtilityNonOccludingClass(const std::string& cls)
{
    return cls == "SysShadow" ||
           cls == "tooltips_class32" ||
           cls == "IME" ||
           cls == "MSCTFIME UI" ||
           cls == "EdgeUiInputTopWndClass" ||
           cls == "ForegroundStaging" ||
           cls == "TaskListThumbnailWnd" ||
           cls == "Xaml_WindowedPopupClass" ||
           cls == "Windows.UI.Core.CoreWindow" ||
           cls == "ApplicationFrameInputSinkWindow" ||
           cls == "WorkerW" ||
           cls == "Progman";
}
} // namespace

WindowManager::WindowManager(const AppConfig& cfg)
    : cfg_(cfg)
    , paused_(cfg.startPaused)
    , selfElevated_(IsCurrentProcessElevated())
    , selfPid_(GetCurrentProcessId())
{
    journalPath_ = JoinPath(AppDataDir(), L"journal.tsv");
}

WindowManager::~WindowManager()
{
    Shutdown();
}

bool WindowManager::Start()
{
    if (running_) return true;
    if (!compositor_.Initialize(cfg_))
    {
        Logger::Get().Warn("GlassCompositor::Initialize failed.");
        return false;
    }

    running_ = true;
    s_instance_ = this;

    DWORD flags = WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS;
    hookObjRange_ = SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_LOCATIONCHANGE, nullptr, WinEventProc, 0, 0, flags);
    hookFg_ = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, WinEventProc, 0, 0, flags);
    hookMoveSize_ = SetWinEventHook(EVENT_SYSTEM_MOVESIZESTART, EVENT_SYSTEM_MOVESIZEEND, nullptr, WinEventProc, 0, 0, flags);

    if (!paused_) Sweep();
    return true;
}

void WindowManager::Shutdown()
{
    if (!running_) return;
    running_ = false;

    if (hookObjRange_) { UnhookWinEvent(hookObjRange_); hookObjRange_ = nullptr; }
    if (hookFg_) { UnhookWinEvent(hookFg_); hookFg_ = nullptr; }
    if (hookMoveSize_) { UnhookWinEvent(hookMoveSize_); hookMoveSize_ = nullptr; }
    if (s_instance_ == this) s_instance_ = nullptr;

    DetachAll();
    compositor_.Shutdown();
}

void CALLBACK WindowManager::WinEventProc(
    HWINEVENTHOOK hook,
    DWORD event,
    HWND hwnd,
    LONG idObject,
    LONG idChild,
    DWORD idEventThread,
    DWORD dwmsEventTime)
{
    (void)hook;
    (void)idEventThread;
    (void)dwmsEventTime;
    WindowManager* self = s_instance_;
    if (!self || !self->running_ || self->paused_) return;

    if (event == EVENT_SYSTEM_MOVESIZESTART)
    {
        self->inMoveSize_ = true;
        return;
    }
    if (event == EVENT_SYSTEM_MOVESIZEEND)
    {
        self->inMoveSize_ = false;
        if (hwnd)
        {
            auto it = self->managed_.find(hwnd);
            if (it != self->managed_.end())
            {
                self->SyncGeometry(it->second, true);
                self->compositor_.Commit();
            }
        }
        return;
    }

    if (event == EVENT_SYSTEM_FOREGROUND)
    {
        HWND root = hwnd ? GetAncestor(hwnd, GA_ROOT) : nullptr;
        if (!root) root = hwnd;
        HWND owner = root ? GetWindow(root, GW_OWNER) : nullptr;
        self->SyncFocusStyles(root);
        self->RestackAll(root, owner);
        self->compositor_.Commit();
        return;
    }

    if (!hwnd)
    {
        if (event == EVENT_OBJECT_REORDER)
        {
            HWND fg = GetForegroundWindow();
            HWND fgRoot = fg ? GetAncestor(fg, GA_ROOT) : nullptr;
            self->RestackAll(fgRoot ? fgRoot : fg, nullptr);
        }
        return;
    }

    if (event == EVENT_OBJECT_REORDER && hwnd == GetDesktopWindow())
    {
        HWND fg = GetForegroundWindow();
        HWND fgRoot = fg ? GetAncestor(fg, GA_ROOT) : nullptr;
        self->RestackAll(fgRoot ? fgRoot : fg, nullptr);
        return;
    }

    if (idObject != OBJID_WINDOW || idChild != CHILDID_SELF) return;

    if (event == EVENT_OBJECT_LOCATIONCHANGE)
    {
        auto it = self->managed_.find(hwnd);
        if (it != self->managed_.end())
        {
            self->SyncGeometry(it->second, false);
            self->compositor_.Commit();
        }
        return;
    }

    if (event == EVENT_OBJECT_REORDER)
    {
        if (self->managed_.find(hwnd) != self->managed_.end())
        {
            self->RestackAll(hwnd, nullptr);
        }
        return;
    }

    if (event == EVENT_OBJECT_HIDE || event == EVENT_OBJECT_DESTROY)
    {
        if (self->managed_.find(hwnd) != self->managed_.end())
        {
            self->Detach(hwnd, event == EVENT_OBJECT_HIDE);
        }
        return;
    }

    if (event == EVENT_OBJECT_SHOW)
    {
        HWND owner = GetWindow(hwnd, GW_OWNER);
        if (owner && self->managed_.find(owner) != self->managed_.end())
        {
            self->RestackAll(owner, nullptr);
        }
        if (self->managed_.find(hwnd) == self->managed_.end())
        {
            auto rit = self->retryAfterTick_.find(hwnd);
            if (rit == self->retryAfterTick_.end() || static_cast<LONG>(GetTickCount() - rit->second) >= 0)
            {
                if (self->IsEligibleWindow(hwnd)) self->Attach(hwnd);
            }
        }
        return;
    }
}

bool WindowManager::IsWindowFullscreen(HWND hwnd) const
{
    RECT wr = VisibleBounds(hwnd);
    RECT mr = MonitorBounds(hwnd);
    int tol = 2;
    return wr.left <= mr.left + tol &&
           wr.top <= mr.top + tol &&
           wr.right >= mr.right - tol &&
           wr.bottom >= mr.bottom - tol;
}

bool WindowManager::IsEligibleWindow(HWND hwnd, std::string* outReason) const
{
    if (!hwnd || !IsWindow(hwnd) || !IsWindowVisible(hwnd) || IsIconic(hwnd))
    {
        if (outReason) *outReason = "hidden_or_minimized";
        return false;
    }
    if (paneHwnds_.find(hwnd) != paneHwnds_.end())
    {
        if (outReason) *outReason = "own_pane";
        return false;
    }
    if (GetAncestor(hwnd, GA_ROOT) != hwnd)
    {
        if (outReason) *outReason = "not_root";
        return false;
    }
    if (IsCloaked(hwnd))
    {
        if (outReason) *outReason = "cloaked";
        return false;
    }

    LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if ((ex & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE)) != 0)
    {
        if (outReason) *outReason = "toolwindow";
        return false;
    }
    LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    if (GetWindow(hwnd, GW_OWNER) != nullptr)
    {
        if (!cfg_.applyToDialogs || (style & WS_CAPTION) != WS_CAPTION)
        {
            if (outReason) *outReason = "owned_popup";
            return false;
        }
    }
    if (!cfg_.applyToDialogs && (style & DS_MODALFRAME) != 0)
    {
        if (outReason) *outReason = "dialog";
        return false;
    }

    RECT r = VisibleBounds(hwnd);
    int w = r.right - r.left;
    int h = r.bottom - r.top;
    if (w < cfg_.minWidth || h < cfg_.minHeight)
    {
        if (outReason) *outReason = "too_small";
        return false;
    }
    if (cfg_.ignoreFullscreen && IsWindowFullscreen(hwnd))
    {
        if (outReason) *outReason = "fullscreen";
        return false;
    }
    return true;
}

bool WindowManager::HasAnyLightPane() const
{
    for (const auto& kv : managed_)
    {
        if (kv.second.pane && kv.second.pane->isLight) return true;
    }
    return false;
}

bool WindowManager::IsNonOccluding(HWND p, HWND ignorePane, HWND target) const
{
    if (!p || p == ignorePane) return true;
    if (!IsWindowVisible(p) || IsIconic(p) || IsCloaked(p)) return true;

    // Owned popups/dropdowns/toolbars belonging to target sit intentionally above target.
    if (target && GetWindow(p, GW_OWNER) == target) return true;

    // Any other pane or managed window from our engine MUST NOT sit between target and its pane.
    if (paneHwnds_.find(p) != paneHwnds_.end() || managed_.find(p) != managed_.end())
    {
        return false;
    }
    if (ProcessId(p) == selfPid_) return false;

    std::string cls = ClassName(p);
    if (IsUtilityNonOccludingClass(cls)) return true;

    LONG_PTR ex = GetWindowLongPtrW(p, GWL_EXSTYLE);
    if ((ex & WS_EX_TOOLWINDOW) != 0) return true;
    if ((ex & WS_EX_TRANSPARENT) != 0) return true; // Decorative click-through overlays (e.g. Windhawk)

    RECT r{};
    if (GetWindowRect(p, &r))
    {
        if ((r.right - r.left) < 20 || (r.bottom - r.top) < 20) return true;
    }

    if ((ex & WS_EX_LAYERED) != 0)
    {
        COLORREF key = 0;
        BYTE alpha = 255;
        DWORD flags = 0;
        if (!GetLayeredWindowAttributes(p, &key, &alpha, &flags)) return true;
        if ((flags & LWA_ALPHA) != 0 && alpha == 0) return true;
    }
    return false;
}

bool WindowManager::IsBehind(HWND pane, HWND target) const
{
    if (!pane || !target) return false;
    HWND p = GetWindow(pane, GW_HWNDPREV);
    int guard = 0;
    while (p && guard++ < 64)
    {
        if (p == target) return true;
        if (!IsNonOccluding(p, pane, target)) return false;
        p = GetWindow(p, GW_HWNDPREV);
    }
    return false;
}

bool WindowManager::IsInFront(HWND pane, HWND target) const
{
    if (!pane || !target) return false;
    HWND p = GetWindow(pane, GW_HWNDNEXT);
    int guard = 0;
    while (p && guard++ < 64)
    {
        if (p == target) return true;
        if (!IsNonOccluding(p, pane, target)) return false;
        p = GetWindow(p, GW_HWNDNEXT);
    }
    return false;
}

HWND WindowManager::FindVisibleOwnedPopup(HWND target, HWND ignorePane) const
{
    if (!target) return nullptr;
    HWND p = GetWindow(target, GW_HWNDPREV);
    int guard = 0;
    while (p && guard++ < 64)
    {
        if (p != ignorePane && paneHwnds_.find(p) == paneHwnds_.end() &&
            IsWindowVisible(p) && !IsIconic(p) && !IsCloaked(p) &&
            GetWindow(p, GW_OWNER) == target)
        {
            return p;
        }
        p = GetWindow(p, GW_HWNDPREV);
    }
    return nullptr;
}

HWND WindowManager::FindInsertAfterForFront(HWND pane, HWND target) const
{
    bool targetTopmost = (GetWindowLongPtrW(target, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
    HWND owned = FindVisibleOwnedPopup(target, pane);
    if (owned)
    {
        bool ownedTopmost = (GetWindowLongPtrW(owned, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
        if (targetTopmost || !ownedTopmost)
        {
            return owned;
        }
    }

    HWND p = GetWindow(target, GW_HWNDPREV);
    int guard = 0;
    while (p && guard++ < 64)
    {
        if (p != pane && IsWindowVisible(p) && !IsIconic(p) && !IsCloaked(p))
        {
            bool pTopmost = (GetWindowLongPtrW(p, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
            if (!targetTopmost && pTopmost)
            {
                // Crossed topmost/non-topmost band boundary: place at top of non-topmost band.
                return HWND_TOP;
            }
            if (!IsNonOccluding(p, pane, target))
            {
                return p;
            }
        }
        p = GetWindow(p, GW_HWNDPREV);
    }
    return targetTopmost ? HWND_TOPMOST : HWND_TOP;
}

HWND WindowManager::FindLowestTopmostWindow(HWND ignorePane) const
{
    HWND lowest = nullptr;
    for (HWND cur = GetTopWindow(nullptr); cur; cur = GetWindow(cur, GW_HWNDNEXT))
    {
        LONG_PTR ex = GetWindowLongPtrW(cur, GWL_EXSTYLE);
        if ((ex & WS_EX_TOPMOST) == 0) break;
        if (cur == ignorePane || paneHwnds_.find(cur) != paneHwnds_.end()) continue;
        if (IsWindowVisible(cur) && !IsIconic(cur) && !IsCloaked(cur))
        {
            lowest = cur;
        }
    }
    return lowest;
}

bool WindowManager::NeedsDemotion(const ManagedWindow& m, HWND fgRoot) const
{
    if (!m.promotedTopmostForFg || !m.pane || !m.pane->paneHwnd) return false;
    if (FindVisibleOwnedPopup(m.hwnd, m.pane->paneHwnd) != nullptr) return true;
    bool atBandTop = (!m.isBehind && FindInsertAfterForFront(m.pane->paneHwnd, m.hwnd) == HWND_TOP);
    return (!atBandTop && m.hwnd != fgRoot);
}

bool WindowManager::PlacePane(ManagedWindow& m, const RECT& visRect, bool forceShow)
{
    if (!m.pane || !m.pane->paneHwnd) return false;
    HWND pane = m.pane->paneHwnd;
    HWND target = m.hwnd;

    int bleed = m.isBehind ? cfg_.edgeBleed : 0;
    int x = visRect.left - bleed;
    int y = visRect.top - bleed;
    int w = (std::max)(1L, (visRect.right - visRect.left) + bleed * 2);
    int h = (std::max)(1L, (visRect.bottom - visRect.top) + bleed * 2);

    UINT baseFlags = SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOSENDCHANGING | (forceShow ? SWP_SHOWWINDOW : 0);

    bool targetTopmost = (GetWindowLongPtrW(target, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
    bool paneTopmost = (GetWindowLongPtrW(pane, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;

    HWND fg = GetForegroundWindow();
    HWND fgRoot = fg ? GetAncestor(fg, GA_ROOT) : nullptr;
    if (!fgRoot) fgRoot = fg;
    bool isFg = (target == fgRoot);

    if (m.isBehind)
    {
        if (targetTopmost != paneTopmost || m.promotedTopmostForFg)
        {
            SetWindowPos(pane, targetTopmost ? HWND_TOPMOST : HWND_NOTOPMOST,
                         0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOSENDCHANGING);
            m.promotedTopmostForFg = false;
        }

        bool alreadyOk = !forceShow && IsBehind(pane, target);
        SetWindowPos(pane, alreadyOk ? nullptr : target, x, y, w, h,
                     baseFlags | (alreadyOk ? SWP_NOZORDER : 0));

        if (!IsBehind(pane, target))
        {
            SetWindowPos(pane, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOSENDCHANGING);
            SetWindowPos(pane, target, x, y, w, h, baseFlags);
        }
        return IsBehind(pane, target);
    }

    HWND owned = FindVisibleOwnedPopup(target, pane);
    if (!isFg || targetTopmost || owned != nullptr)
    {
        if (targetTopmost != paneTopmost || m.promotedTopmostForFg)
        {
            SetWindowPos(pane, targetTopmost ? HWND_TOPMOST : HWND_NOTOPMOST,
                         0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOSENDCHANGING);
            m.promotedTopmostForFg = false;
        }
        bool alreadyOk = !forceShow && IsInFront(pane, target) &&
                         (!owned || IsBehind(owned, pane) == false);
        HWND after = alreadyOk ? nullptr : (owned ? owned : FindInsertAfterForFront(pane, target));
        SetWindowPos(pane, after, x, y, w, h, baseFlags | (alreadyOk ? SWP_NOZORDER : 0));
        if (IsInFront(pane, target)) return true;

        // If Win32 foreground lock prevented HWND_TOP from moving pane above the top non-topmost
        // window, place pane at the bottom of the TOPMOST band (below all TOPMOST windows/popups).
        if (!targetTopmost && owned == nullptr && after == HWND_TOP)
        {
            HWND lowestTop = FindLowestTopmostWindow(pane);
            SetWindowPos(pane, lowestTop ? lowestTop : HWND_TOPMOST, x, y, w, h, baseFlags);
            m.promotedTopmostForFg = true;
            return IsInFront(pane, target);
        }
        return false;
    }

    // Active foreground window without owned popups: promote in one step to bottom of TOPMOST band
    // so Windows foreground lock never demotes the pane and clicking never bounces/flashes.
    if (!forceShow && IsInFront(pane, target))
    {
        SetWindowPos(pane, nullptr, x, y, w, h, baseFlags | SWP_NOZORDER);
        return true;
    }

    HWND lowestTop = FindLowestTopmostWindow(pane);
    SetWindowPos(pane, lowestTop ? lowestTop : HWND_TOPMOST, x, y, w, h, baseFlags);
    m.promotedTopmostForFg = true;
    return IsInFront(pane, target);
}

void WindowManager::ApplyBehindAlpha(ManagedWindow& m, int alpha)
{
    alpha = std::clamp(alpha, 40, 255);
    if (!m.addedLayered && m.origAlpha < 0)
    {
        LONG_PTR ex = GetWindowLongPtrW(m.hwnd, GWL_EXSTYLE);
        if ((ex & WS_EX_LAYERED) != 0)
        {
            COLORREF key = 0;
            BYTE a = 255;
            DWORD flags = 0;
            if (GetLayeredWindowAttributes(m.hwnd, &key, &a, &flags) && (flags & LWA_ALPHA) != 0)
            {
                m.origAlpha = a;
            }
            else
            {
                m.origAlpha = 255;
            }
        }
        else
        {
            SetWindowLongPtrW(m.hwnd, GWL_EXSTYLE, ex | WS_EX_LAYERED);
            m.addedLayered = true;
        }
    }
    if (m.curAlpha != alpha)
    {
        if (!SetLayeredWindowAttributes(m.hwnd, 0, static_cast<BYTE>(alpha), LWA_ALPHA))
        {
            Logger::Get().Warn("SetLayeredWindowAttributes failed for " + m.proc +
                " err=" + std::to_string(GetLastError()));
        }
        else
        {
            m.curAlpha = alpha;
        }
    }
    WriteJournal();
}

void WindowManager::RestoreBehindAlpha(ManagedWindow& m)
{
    if (!IsWindow(m.hwnd) || ProcessId(m.hwnd) != m.pid) return;
    if (m.addedLayered)
    {
        LONG_PTR ex = GetWindowLongPtrW(m.hwnd, GWL_EXSTYLE);
        if ((ex & WS_EX_LAYERED) != 0)
        {
            SetWindowLongPtrW(m.hwnd, GWL_EXSTYLE, ex & ~WS_EX_LAYERED);
        }
    }
    else if (m.origAlpha >= 0)
    {
        SetLayeredWindowAttributes(m.hwnd, 0, static_cast<BYTE>(m.origAlpha), LWA_ALPHA);
    }
}

void WindowManager::Attach(HWND hwnd)
{
    std::string proc = ProcessName(hwnd);
    std::string cls = ClassName(hwnd);
    if (proc.empty() || cfg_.IsIgnored(proc, cls)) return;

    DWORD pid = ProcessId(hwnd);
    if (pid == 0 || pid == selfPid_) return;

    if (!selfElevated_ && IsProcessElevated(pid))
    {
        if (elevatedLoggedPids_.find(pid) == elevatedLoggedPids_.end())
        {
            elevatedLoggedPids_.insert(pid);
            ++elevatedSkippedCount_;
            Logger::Get().Warn("Skipping elevated window " + proc +
                " (pid=" + std::to_string(pid) + "). Run 启动(管理员).cmd to manage elevated apps.");
        }
        return;
    }

    std::string title = WindowTitle(hwnd);
    ResolvedRulePolicy policy = cfg_.ResolveWindow(proc, cls, title);

    WindowTheme theme = WindowTheme::Dark;
    if (policy.theme == ThemePolicy::Light) theme = WindowTheme::Light;
    else if (policy.theme == ThemePolicy::Dark) theme = WindowTheme::Dark;
    else if (policy.theme == ThemePolicy::System) theme = IsSystemLightTheme() ? WindowTheme::Light : WindowTheme::Dark;
    else theme = compositor_.DetectWindowTheme(hwnd, cfg_.keying.lightMedianThreshold);

    bool useBehind = false;
    if (policy.mode == GlassMode::Behind) useBehind = true;
    else useBehind = !compositor_.DwmSharedSupported();

    bool isLightSurface = (theme == WindowTheme::Light);

    HWND fg = GetForegroundWindow();
    HWND fgRoot = fg ? GetAncestor(fg, GA_ROOT) : nullptr;
    bool focused = (fgRoot == hwnd || fg == hwnd);
    const GlassStyle& st = focused ? policy.focused : policy.unfocused;

    auto pane = compositor_.CreatePane(hwnd, useBehind, isLightSurface, focused, st, cfg_.keying, cfg_.cornerRadiusDip);
    if (!pane) return;

    DWORD now = GetTickCount();
    ManagedWindow m;
    m.hwnd = hwnd;
    m.pid = pid;
    m.proc = std::move(proc);
    m.cls = std::move(cls);
    m.title = std::move(title);
    m.policy = std::move(policy);
    m.theme = theme;
    m.isBehind = useBehind;
    m.focused = focused;
    m.attachedTick = now;
    m.lastThemeCheckTick = now;
    m.pane = std::move(pane);

    if (m.isBehind)
    {
        int alpha = isLightSurface ? st.lightBehindOpacity : st.behindOpacity;
        ApplyBehindAlpha(m, alpha);
    }

    paneHwnds_.insert(m.pane->paneHwnd);
    SyncGeometry(m, true);
    compositor_.Commit();

    Logger::Get().Info("Attached " + m.proc + " [" + m.cls + "] mode=" +
        (m.isBehind ? (isLightSurface ? "behind(light)" : "behind(dark)")
                    : (isLightSurface ? "dwm_shared(light)" : "dwm_shared(dark)")));
    managed_[hwnd] = std::move(m);
}

void WindowManager::Detach(HWND hwnd, bool restoreTargetAlpha)
{
    auto it = managed_.find(hwnd);
    if (it == managed_.end()) return;

    ManagedWindow& m = it->second;
    if (m.isBehind && restoreTargetAlpha)
    {
        RestoreBehindAlpha(m);
    }
    if (m.pane)
    {
        paneHwnds_.erase(m.pane->paneHwnd);
        compositor_.DestroyPane(m.pane);
    }
    managed_.erase(it);
    WriteJournal();
}

void WindowManager::DetachAll()
{
    std::vector<HWND> keys;
    keys.reserve(managed_.size());
    for (const auto& kv : managed_) keys.push_back(kv.first);
    for (HWND h : keys) Detach(h, true);
    paneHwnds_.clear();
    WriteJournal();
}

void WindowManager::SyncGeometry(ManagedWindow& m, bool force)
{
    if (!m.pane || !m.pane->paneHwnd || !IsWindow(m.hwnd)) return;

    RECT raw = RawBounds(m.hwnd);
    RECT vis = VisibleBounds(m.hwnd);
    if (vis.right <= vis.left || vis.bottom <= vis.top) return;

    bool maximized = (IsZoomed(m.hwnd) != FALSE);
    bool changed = force || !RectEquals(raw, m.lastRaw) || !RectEquals(vis, m.lastVis) || (maximized != m.lastMaximized);
    if (!changed) return;

    m.lastRaw = raw;
    m.lastVis = vis;
    m.lastMaximized = maximized;

    bool zOk = PlacePane(m, vis, force);
    if (zOk) m.zFailStreak = 0;
    else
    {
        m.zFailStreak++;
        zRetryCount_++;
    }

    UINT dpi = WindowDpi(m.hwnd);
    compositor_.UpdatePaneGeometry(*m.pane, raw, vis, dpi, maximized, cfg_.cornerRadiusDip);
}

void WindowManager::SyncFocusStyles(HWND fgRoot)
{
    for (auto& kv : managed_)
    {
        ManagedWindow& m = kv.second;
        bool nowFocused = (m.hwnd == fgRoot);
        if (nowFocused != m.focused)
        {
            m.focused = nowFocused;
            const GlassStyle& st = nowFocused ? m.policy.focused : m.policy.unfocused;
            compositor_.UpdatePaneStyle(*m.pane, nowFocused, st, cfg_.keying);
            if (m.isBehind)
            {
                int alpha = m.pane->isLight ? st.lightBehindOpacity : st.behindOpacity;
                ApplyBehindAlpha(m, alpha);
            }
        }
    }
}

void WindowManager::RestackAll(HWND priority1, HWND priority2)
{
    if (restacking_ || managed_.empty()) return;
    restacking_ = true;

    HWND fg = GetForegroundWindow();
    HWND fgRoot = fg ? GetAncestor(fg, GA_ROOT) : nullptr;
    if (!fgRoot) fgRoot = fg;

    // Demote any previously foreground-promoted pane that is no longer eligible for promotion.
    for (auto& kv : managed_)
    {
        ManagedWindow& m = kv.second;
        if (NeedsDemotion(m, fgRoot))
        {
            bool targetTopmost = (GetWindowLongPtrW(m.hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
            if (!targetTopmost)
            {
                SetWindowPos(m.pane->paneHwnd, HWND_NOTOPMOST,
                             0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOSENDCHANGING);
                HWND after = FindInsertAfterForFront(m.pane->paneHwnd, m.hwnd);
                SetWindowPos(m.pane->paneHwnd, after,
                             0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOSENDCHANGING);
            }
            m.promotedTopmostForFg = false;
        }
    }

    auto fixOne = [&](ManagedWindow& m) {
        if (!m.pane || !m.pane->paneHwnd || !IsWindow(m.hwnd)) return;
        bool needDemote = NeedsDemotion(m, fgRoot);
        bool ok = !needDemote && (m.isBehind ? IsBehind(m.pane->paneHwnd, m.hwnd) : IsInFront(m.pane->paneHwnd, m.hwnd));
        if (ok)
        {
            m.zFailStreak = 0;
            return;
        }
        RECT vis = VisibleBounds(m.hwnd);
        if (vis.right <= vis.left || vis.bottom <= vis.top) vis = m.lastVis;
        if (PlacePane(m, vis, false))
        {
            m.zFailStreak = 0;
        }
        else
        {
            m.zFailStreak++;
            zRetryCount_++;
        }
    };

    // Walk actual desktop Z-order top-to-bottom so adjacent stacked windows settle in one pass.
    std::vector<HWND> ordered;
    ordered.reserve(managed_.size());
    std::unordered_set<HWND> added;

    if (fgRoot && managed_.find(fgRoot) != managed_.end())
    {
        ordered.push_back(fgRoot);
        added.insert(fgRoot);
    }
    if (priority1 && added.find(priority1) == added.end() && managed_.find(priority1) != managed_.end())
    {
        ordered.push_back(priority1);
        added.insert(priority1);
    }
    if (priority2 && added.find(priority2) == added.end() && managed_.find(priority2) != managed_.end())
    {
        ordered.push_back(priority2);
        added.insert(priority2);
    }

    for (HWND cur = GetTopWindow(nullptr); cur; cur = GetWindow(cur, GW_HWNDNEXT))
    {
        if (added.find(cur) == added.end() && managed_.find(cur) != managed_.end())
        {
            ordered.push_back(cur);
            added.insert(cur);
        }
    }

    for (HWND h : ordered)
    {
        auto it = managed_.find(h);
        if (it != managed_.end()) fixOne(it->second);
    }

    restacking_ = false;
}

void WindowManager::Sweep()
{
    if (!running_ || paused_) return;

    DWORD now = GetTickCount();

    // 1. Validate existing managed windows. Never drop a dwm_shared pane for Z-order churn;
    //    only detach a behind pane if it is stuck in front covering its target.
    std::vector<HWND> toDetach;
    for (auto& kv : managed_)
    {
        HWND hwnd = kv.first;
        ManagedWindow& m = kv.second;
        if (!IsWindow(hwnd) || !IsWindowVisible(hwnd) || IsIconic(hwnd) || IsCloaked(hwnd) ||
            (cfg_.ignoreFullscreen && IsWindowFullscreen(hwnd)))
        {
            toDetach.push_back(hwnd);
            continue;
        }
        if (m.isBehind && m.zFailStreak >= 45 && m.pane && IsInFront(m.pane->paneHwnd, hwnd))
        {
            Logger::Get().Warn("Behind pane trapped in front of " + m.proc + "; detaching for recovery.");
            retryAfterTick_[hwnd] = now + 3000;
            unexpectedDetachCount_++;
            toDetach.push_back(hwnd);
            continue;
        }
        if (m.isBehind)
        {
            LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
            if ((ex & WS_EX_LAYERED) == 0)
            {
                SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex | WS_EX_LAYERED);
                SetLayeredWindowAttributes(hwnd, 0, static_cast<BYTE>(m.curAlpha), LWA_ALPHA);
            }
        }
    }
    for (HWND h : toDetach) Detach(h, true);

    // 2. Discover new eligible windows
    struct Ctx { WindowManager* self; DWORD now; } ctx{ this, now };
    EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
        auto* c = reinterpret_cast<Ctx*>(lp);
        if (c->self->managed_.find(hwnd) != c->self->managed_.end()) return TRUE;

        auto rit = c->self->retryAfterTick_.find(hwnd);
        if (rit != c->self->retryAfterTick_.end())
        {
            if (static_cast<LONG>(c->now - rit->second) < 0) return TRUE;
            c->self->retryAfterTick_.erase(rit);
        }

        if (c->self->IsEligibleWindow(hwnd))
        {
            c->self->Attach(hwnd);
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&ctx));

    ReevaluateThemes(false);
}

void WindowManager::FrameTick()
{
    if (!running_ || paused_) return;

    bool anyDcomp = false;
    HWND fg = GetForegroundWindow();
    HWND fgRoot = fg ? GetAncestor(fg, GA_ROOT) : nullptr;
    if (!fgRoot) fgRoot = fg;
    SyncFocusStyles(fgRoot);

    for (auto& kv : managed_)
    {
        ManagedWindow& m = kv.second;
        if (!IsWindow(m.hwnd)) continue;

        RECT raw = RawBounds(m.hwnd);
        RECT vis = VisibleBounds(m.hwnd);
        bool maximized = (IsZoomed(m.hwnd) != FALSE);
        if (!RectEquals(raw, m.lastRaw) || !RectEquals(vis, m.lastVis) || maximized != m.lastMaximized || inMoveSize_)
        {
            SyncGeometry(m, false);
            anyDcomp = true;
        }
        else if (m.pane && m.pane->paneHwnd)
        {
            bool needDemote = NeedsDemotion(m, fgRoot);
            bool zOk = !needDemote && (m.isBehind ? IsBehind(m.pane->paneHwnd, m.hwnd) : IsInFront(m.pane->paneHwnd, m.hwnd));
            if (!zOk)
            {
                if (PlacePane(m, vis, false)) m.zFailStreak = 0;
                else { m.zFailStreak++; zRetryCount_++; }
            }
            else
            {
                m.zFailStreak = 0;
            }
        }
    }

    if (compositor_.TickWallpaper(HasAnyLightPane()))
    {
        anyDcomp = true;
    }
    if (anyDcomp)
    {
        compositor_.Commit();
    }
}

void WindowManager::SetPaused(bool paused)
{
    if (paused_ == paused) return;
    paused_ = paused;
    if (paused_)
    {
        Logger::Get().Info("Paused: detaching panes and restoring target opacity.");
        DetachAll();
    }
    else
    {
        Logger::Get().Info("Resumed: attaching panes.");
        Sweep();
    }
}

void WindowManager::ReloadConfig(const AppConfig& cfg)
{
    cfg_ = cfg;
    DetachAll();
    elevatedLoggedPids_.clear();
    retryAfterTick_.clear();
    compositor_.UpdateConfig(cfg_, true);
    if (!paused_) Sweep();
}

void WindowManager::RefreshWallpaper()
{
    compositor_.RefreshStaticWallpaper(HasAnyLightPane());
}

void WindowManager::ReevaluateThemes(bool allWindows)
{
    if (!running_ || paused_ || managed_.empty()) return;

    DWORD now = GetTickCount();
    HWND fg = GetForegroundWindow();
    HWND fgRoot = fg ? GetAncestor(fg, GA_ROOT) : nullptr;
    if (!fgRoot) fgRoot = fg;

    bool sysLight = IsSystemLightTheme();
    bool changed = false;
    for (auto& kv : managed_)
    {
        ManagedWindow& m = kv.second;
        if (!m.pane || !IsWindow(m.hwnd)) continue;
        bool isAuto = (m.policy.theme == ThemePolicy::Auto);
        bool isSys = (m.policy.theme == ThemePolicy::System);
        if (!isAuto && !(allWindows && isSys)) continue;

        bool shouldCheck = allWindows;
        if (!shouldCheck && isAuto)
        {
            DWORD age = now - m.attachedTick;
            DWORD sinceCheck = now - m.lastThemeCheckTick;
            if (age >= 1000 && age <= 2500 && m.lastThemeCheckTick == m.attachedTick)
            {
                shouldCheck = true;
            }
            else if (m.hwnd == fgRoot && sinceCheck >= 4000)
            {
                shouldCheck = true;
            }
        }
        if (!shouldCheck) continue;

        m.lastThemeCheckTick = now;
        WindowTheme newTheme = isSys
            ? (sysLight ? WindowTheme::Light : WindowTheme::Dark)
            : compositor_.DetectWindowTheme(m.hwnd, cfg_.keying.lightMedianThreshold);
        if (newTheme != m.theme)
        {
            m.theme = newTheme;
            bool isLight = (newTheme == WindowTheme::Light);
            const GlassStyle& st = m.focused ? m.policy.focused : m.policy.unfocused;
            compositor_.UpdatePaneTheme(*m.pane, isLight, m.focused, st, cfg_.keying);
            if (m.isBehind)
            {
                ApplyBehindAlpha(m, isLight ? st.lightBehindOpacity : st.behindOpacity);
            }
            Logger::Get().Info("Theme switched for " + m.proc + " -> " + (isLight ? "light" : "dark"));
            changed = true;
        }
    }

    if (changed)
    {
        compositor_.Commit();
    }
}

void WindowManager::WriteJournal()
{
    if (journalPath_.empty()) return;
    bool anyLayered = false;
    for (const auto& kv : managed_)
    {
        if (kv.second.isBehind && (kv.second.addedLayered || kv.second.origAlpha >= 0))
        {
            anyLayered = true;
            break;
        }
    }
    if (!anyLayered)
    {
        DeleteFileW(journalPath_.c_str());
        return;
    }

    FILE* f = nullptr;
    if (_wfopen_s(&f, journalPath_.c_str(), L"wb") != 0 || !f) return;
    for (const auto& kv : managed_)
    {
        const auto& m = kv.second;
        if (!m.isBehind) continue;
        std::fprintf(f, "%llu\t%lu\t%d\t%d\n",
                     static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(m.hwnd)),
                     static_cast<unsigned long>(m.pid),
                     m.addedLayered ? 1 : 0,
                     m.origAlpha);
    }
    std::fclose(f);
}

int WindowManager::RestoreFromJournal()
{
    std::wstring path = JoinPath(AppDataDir(), L"journal.tsv");
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) return 0;

    int restored = 0;
    std::string line;
    while (std::getline(in, line))
    {
        if (line.empty()) continue;
        std::stringstream ss(line);
        unsigned long long hwndVal = 0;
        unsigned long pidVal = 0;
        int addedLayered = 0;
        int origAlpha = -1;
        if (!(ss >> hwndVal >> pidVal >> addedLayered >> origAlpha)) continue;

        HWND hwnd = reinterpret_cast<HWND>(static_cast<uintptr_t>(hwndVal));
        if (!hwnd || !IsWindow(hwnd) || ProcessId(hwnd) != static_cast<DWORD>(pidVal)) continue;

        if (addedLayered)
        {
            LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
            if ((ex & WS_EX_LAYERED) != 0) SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex & ~WS_EX_LAYERED);
        }
        else if (origAlpha >= 0)
        {
            SetLayeredWindowAttributes(hwnd, 0, static_cast<BYTE>(origAlpha), LWA_ALPHA);
        }
        ++restored;
    }
    in.close();
    DeleteFileW(path.c_str());
    return restored;
}

ManagerStats WindowManager::Stats() const
{
    ManagerStats s;
    s.totalManaged = managed_.size();
    for (const auto& kv : managed_)
    {
        if (!kv.second.isBehind)
        {
            s.dwmSharedCount++;
            if (kv.second.theme == WindowTheme::Light) s.dwmSharedLightCount++;
            else s.dwmSharedDarkCount++;
        }
        else if (kv.second.theme == WindowTheme::Light) s.behindLightCount++;
        else s.behindDarkCount++;
    }
    s.elevatedSkipped = elevatedSkippedCount_;
    s.zRetries = zRetryCount_;
    s.liveWallpaper = compositor_.IsLiveWallpaperActive();
    s.dwmSharedSupported = compositor_.DwmSharedSupported();
    return s;
}

std::vector<WindowListItem> WindowManager::ListWindows() const
{
    std::vector<WindowListItem> out;
    struct Ctx { const WindowManager* self; std::vector<WindowListItem>* out; } ctx{ this, &out };
    EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
        auto* c = reinterpret_cast<Ctx*>(lp);
        std::string reason;
        if (!c->self->IsEligibleWindow(hwnd, &reason)) return TRUE;

        WindowListItem item;
        item.hwnd = hwnd;
        item.pid = ProcessId(hwnd);
        if (item.pid == c->self->selfPid_) return TRUE;
        item.proc = ProcessName(hwnd);
        item.cls = ClassName(hwnd);
        item.title = WindowTitle(hwnd);
        item.elevated = IsProcessElevated(item.pid);

        if (c->self->cfg_.IsIgnored(item.proc, item.cls))
        {
            item.verdict = "ignored";
            item.reason = "ignore rule";
        }
        else if (!c->self->selfElevated_ && item.elevated)
        {
            item.verdict = "skipped_elevated";
            item.reason = "run as administrator";
        }
        else
        {
            auto pol = c->self->cfg_.ResolveWindow(item.proc, item.cls, item.title);
            item.verdict = GlassModeToString(pol.mode);
            item.reason = std::string("theme=") + ThemePolicyToString(pol.theme);
            if (!pol.ruleName.empty()) item.reason += " rule=" + pol.ruleName;
        }
        c->out->push_back(std::move(item));
        return TRUE;
    }, reinterpret_cast<LPARAM>(&ctx));
    return out;
}

std::string WindowManager::BuildSmokeJson(int durationMs) const
{
    ManagerStats st = Stats();
    std::ostringstream oss;
    oss << "{\n"
        << "  \"architecture\": \"hybrid_gpu_pane_engine\",\n"
        << "  \"durationMs\": " << durationMs << ",\n"
        << "  \"totalManaged\": " << st.totalManaged << ",\n"
        << "  \"dwmSharedCount\": " << st.dwmSharedCount << ",\n"
        << "  \"behindLightCount\": " << st.behindLightCount << ",\n"
        << "  \"behindDarkCount\": " << st.behindDarkCount << ",\n"
        << "  \"elevatedSkipped\": " << st.elevatedSkipped << ",\n"
        << "  \"zRetries\": " << st.zRetries << ",\n"
        << "  \"liveWallpaper\": " << (st.liveWallpaper ? "true" : "false") << ",\n"
        << "  \"dwmSharedSupported\": " << (st.dwmSharedSupported ? "true" : "false") << ",\n"
        << "  \"elevated\": " << (selfElevated_ ? "true" : "false") << "\n"
        << "}\n";
    return oss.str();
}

bool WindowManager::IsPaneBehindTarget(HWND target) const
{
    auto it = managed_.find(target);
    if (it == managed_.end() || !it->second.pane) return false;
    return IsBehind(it->second.pane->paneHwnd, target);
}

bool WindowManager::IsPaneInFrontOfTarget(HWND target) const
{
    auto it = managed_.find(target);
    if (it == managed_.end() || !it->second.pane) return false;
    return IsInFront(it->second.pane->paneHwnd, target);
}

HWND WindowManager::GetPaneHwnd(HWND target) const
{
    auto it = managed_.find(target);
    if (it == managed_.end() || !it->second.pane) return nullptr;
    return it->second.pane->paneHwnd;
}

bool WindowManager::IsPaneLight(HWND target) const
{
    auto it = managed_.find(target);
    if (it == managed_.end() || !it->second.pane) return false;
    return it->second.pane->isLight;
}

bool WindowManager::IsPaneDwmShared(HWND target) const
{
    auto it = managed_.find(target);
    if (it == managed_.end()) return false;
    return !it->second.isBehind;
}

RECT WindowManager::GetPaneRectForTarget(HWND target) const
{
    auto it = managed_.find(target);
    if (it == managed_.end() || !it->second.pane || !it->second.pane->paneHwnd) return RECT{};
    return RawBounds(it->second.pane->paneHwnd);
}

RECT WindowManager::GetThumbnailDestRect(HWND target) const
{
    auto it = managed_.find(target);
    if (it == managed_.end() || !it->second.pane) return RECT{};
    return it->second.pane->lastThumbDest;
}

HRESULT WindowManager::GetLastThumbnailHr(HWND target) const
{
    auto it = managed_.find(target);
    if (it == managed_.end() || !it->second.pane) return E_FAIL;
    return it->second.pane->lastThumbUpdateHr;
}

bool WindowManager::IsPaneTopmost(HWND target) const
{
    auto it = managed_.find(target);
    if (it == managed_.end() || !it->second.pane || !it->second.pane->paneHwnd) return false;
    return (GetWindowLongPtrW(it->second.pane->paneHwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
}
bool WindowManager::IsPaneKeyingEffectAttached(HWND target) const
{
    auto it = managed_.find(target);
    if (it == managed_.end() || !it->second.pane) return false;
    return it->second.pane->effectAttached;
}
} // namespace tw
