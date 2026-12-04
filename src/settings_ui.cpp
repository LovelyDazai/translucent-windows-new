#include "settings_ui.h"
#include "autostart.h"
#include "common.h"
#include "resource.h"
#include "glass_ui_draw.h"

#include <commctrl.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "uxtheme.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "windowscodecs.lib")

namespace tw
{
namespace
{
constexpr wchar_t kSettingsClassName[] = L"TWNew_SettingsUI";
constexpr int kClientWidthDip = 780;
constexpr int kClientHeightDip = 687;
constexpr UINT_PTR kTimerRefreshStats = 101;
constexpr UINT_PTR kTimerClearStatus = 102;
constexpr UINT_PTR kTimerThemeAnim = 103;
constexpr DWORD kDwmUseImmersiveDarkMode = 20;
constexpr DWORD kDwmWindowCornerPreference = 33;
constexpr DWORD kDwmCornerRound = 2;

struct UiPalette
{
    COLORREF bg;
    COLORREF cardBg;
    COLORREF cardBorder;
    COLORREF accent;
    COLORREF accentHover;
    COLORREF accentPress;
    COLORREF accentText;
    COLORREF text;
    COLORREF muted;
    COLORREF btnBg;
    COLORREF btnHover;
    COLORREF btnPress;
    COLORREF btnBorder;
    COLORREF btnDisabledBg;
    COLORREF btnDisabledBorder;
    COLORREF btnDisabledText;
    COLORREF dangerBg;
    COLORREF dangerHover;
    COLORREF dangerPress;
    COLORREF dangerBorder;
    COLORREF dangerText;
    COLORREF comboBg;
    COLORREF comboSel;
    COLORREF chkUncheckedBg;
    COLORREF chkUncheckedBorder;
    COLORREF statusOkText;
    COLORREF versionFill;
    COLORREF versionBorder;
    COLORREF runFill;
    COLORREF runBorder;
    COLORREF runText;
    COLORREF pauseFill;
    COLORREF pauseBorder;
    COLORREF pauseText;
    COLORREF pillTrackBg;
    COLORREF pillTrackBorder;
    COLORREF pillThumbBg;
    COLORREF pillThumbBorder;
    COLORREF pillHoverBg;
    COLORREF pillActiveText;
    COLORREF pillIdleText;
};

constexpr UiPalette kDarkPalette{
    RGB(0x11, 0x16, 0x21), // bg
    RGB(0x19, 0x22, 0x32), // cardBg
    RGB(0x2A, 0x37, 0x4F), // cardBorder
    RGB(0x4C, 0xC2, 0xFF), // accent
    RGB(0x6D, 0xD0, 0xFF), // accentHover
    RGB(0x35, 0xAE, 0xEB), // accentPress
    RGB(0x09, 0x13, 0x20), // accentText
    RGB(0xED, 0xF3, 0xFC), // text
    RGB(0x94, 0xA3, 0xB8), // muted
    RGB(0x22, 0x2E, 0x43), // btnBg
    RGB(0x2C, 0x3B, 0x55), // btnHover
    RGB(0x1A, 0x24, 0x36), // btnPress
    RGB(0x36, 0x46, 0x63), // btnBorder
    RGB(0x1A, 0x22, 0x32), // btnDisabledBg
    RGB(0x24, 0x30, 0x45), // btnDisabledBorder
    RGB(0x64, 0x74, 0x8B), // btnDisabledText
    RGB(0x2B, 0x1D, 0x26), // dangerBg
    RGB(0x3D, 0x26, 0x34), // dangerHover
    RGB(0x22, 0x16, 0x1E), // dangerPress
    RGB(0x5B, 0x30, 0x43), // dangerBorder
    RGB(0xFC, 0xA5, 0xA5), // dangerText
    RGB(0x14, 0x1C, 0x2B), // comboBg
    RGB(0x28, 0x38, 0x52), // comboSel
    RGB(0x13, 0x1A, 0x26), // chkUncheckedBg
    RGB(0x47, 0x55, 0x69), // chkUncheckedBorder
    RGB(0x5C, 0xE6, 0xB0), // statusOkText
    RGB(0x17, 0x32, 0x4A), // versionFill
    RGB(0x2B, 0x5E, 0x8A), // versionBorder
    RGB(0x14, 0x35, 0x2B), // runFill
    RGB(0x22, 0x69, 0x52), // runBorder
    RGB(0x5C, 0xE6, 0xB0), // runText
    RGB(0x3B, 0x2B, 0x1A), // pauseFill
    RGB(0x7A, 0x53, 0x29), // pauseBorder
    RGB(0xFB, 0xBF, 0x24), // pauseText
    RGB(0x11, 0x18, 0x26), // pillTrackBg
    RGB(0x2B, 0x38, 0x50), // pillTrackBorder
    RGB(0x25, 0x34, 0x4E), // pillThumbBg
    RGB(0x4C, 0xC2, 0xFF), // pillThumbBorder
    RGB(0x1C, 0x28, 0x3D), // pillHoverBg
    RGB(0xED, 0xF3, 0xFC), // pillActiveText
    RGB(0x94, 0xA3, 0xB8), // pillIdleText
};

constexpr UiPalette kLightPalette{
    RGB(0xEE, 0xF3, 0xFA), // bg
    RGB(0xFF, 0xFF, 0xFF), // cardBg
    RGB(0xD4, 0xDF, 0xEE), // cardBorder
    RGB(0x0E, 0xA5, 0xE9), // accent
    RGB(0x02, 0x84, 0xC7), // accentHover
    RGB(0x03, 0x69, 0xA1), // accentPress
    RGB(0xFF, 0xFF, 0xFF), // accentText
    RGB(0x1E, 0x29, 0x3B), // text
    RGB(0x64, 0x74, 0x8B), // muted
    RGB(0xF1, 0xF5, 0xF9), // btnBg
    RGB(0xE2, 0xE8, 0xF0), // btnHover
    RGB(0xCB, 0xD5, 0xE1), // btnPress
    RGB(0xCB, 0xD5, 0xE1), // btnBorder
    RGB(0xF8, 0xFA, 0xFC), // btnDisabledBg
    RGB(0xE2, 0xE8, 0xF0), // btnDisabledBorder
    RGB(0x94, 0xA3, 0xB8), // btnDisabledText
    RGB(0xFE, 0xF2, 0xF2), // dangerBg
    RGB(0xFE, 0xE2, 0xE2), // dangerHover
    RGB(0xFE, 0xCA, 0xCA), // dangerPress
    RGB(0xFC, 0xA5, 0xA5), // dangerBorder
    RGB(0xDC, 0x26, 0x26), // dangerText
    RGB(0xF8, 0xFA, 0xFC), // comboBg
    RGB(0xE0, 0xF2, 0xFE), // comboSel
    RGB(0xFF, 0xFF, 0xFF), // chkUncheckedBg
    RGB(0x94, 0xA3, 0xB8), // chkUncheckedBorder
    RGB(0x05, 0x96, 0x69), // statusOkText
    RGB(0xE0, 0xF2, 0xFE), // versionFill
    RGB(0x7D, 0xD3, 0xFC), // versionBorder
    RGB(0xEC, 0xFD, 0xF5), // runFill
    RGB(0x6E, 0xE7, 0xB7), // runBorder
    RGB(0x05, 0x96, 0x69), // runText
    RGB(0xFF, 0xFB, 0xEB), // pauseFill
    RGB(0xFC, 0xD3, 0x4D), // pauseBorder
    RGB(0xD9, 0x77, 0x06), // pauseText
    RGB(0xE5, 0xEC, 0xF6), // pillTrackBg
    RGB(0xCB, 0xD8, 0xEA), // pillTrackBorder
    RGB(0xFF, 0xFF, 0xFF), // pillThumbBg
    RGB(0xB8, 0xC9, 0xDF), // pillThumbBorder
    RGB(0xDC, 0xE6, 0xF3), // pillHoverBg
    RGB(0x0F, 0x17, 0x2A), // pillActiveText
    RGB(0x47, 0x55, 0x69), // pillIdleText
};

enum CtrlId : int
{
    kBtnTogglePause = 2001,
    kBtnRestartAdmin = 2002,
    kChkAutostart = 2010,
    kChkIgnoreFullscreen = 2011,
    kChkApplyDialogs = 2012,
    kChkDebugLog = 2013,
    kChkLightClear = 2014,

    kCmbGlassMode = 2020,
    kSldCornerRadius = 2022,
    kSldFocusedBg = 2023,
    kSldUnfocusedBg = 2024,
    kSldLightOpacity = 2025,
    kSldTintOpacity = 2026,

    kValCornerRadius = 2032,
    kValFocusedBg = 2033,
    kValUnfocusedBg = 2034,
    kValLightOpacity = 2035,
    kValTintOpacity = 2036,

    kCmbWallpaperSource = 2040,
    kSldBlurRadius = 2041,
    kSldSaturation = 2042,
    kSldDarkBaseMix = 2043,
    kSldLightBaseMix = 2044,
    kSldBrightness = 2045,

    kValBlurRadius = 2051,
    kValSaturation = 2052,
    kValDarkBaseMix = 2053,
    kValLightBaseMix = 2054,
    kValBrightness = 2055,

    kLblStatus = 2060,
    kBtnApplySave = 2061,
    kBtnRefreshWall = 2062,
    kBtnResetDefault = 2063,
    kBtnOpenConfig = 2064,
    kBtnHideTray = 2065,
    kBtnExitApp = 2066,
};

enum class ButtonStyle
{
    Secondary,
    Primary,
    Danger,
};

struct HoverTrack
{
    HWND hwnd = nullptr;
    bool hovered = false;
    bool pressed = false;
};

LRESULT CALLBACK HoverSubclassProc(
    HWND hwnd,
    UINT msg,
    WPARAM wParam,
    LPARAM lParam,
    UINT_PTR uIdSubclass,
    DWORD_PTR dwRefData)
{
    auto* track = reinterpret_cast<HoverTrack*>(dwRefData);
    switch (msg)
    {
    case WM_MOUSEMOVE:
        if (track && !track->hovered)
        {
            track->hovered = true;
            TRACKMOUSEEVENT tme{};
            tme.cbSize = sizeof(tme);
            tme.dwFlags = TME_LEAVE;
            tme.hwndTrack = hwnd;
            TrackMouseEvent(&tme);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        break;
    case WM_MOUSELEAVE:
        if (track)
        {
            track->hovered = false;
            track->pressed = false;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        break;
    case WM_LBUTTONDOWN:
        if (track)
        {
            track->pressed = true;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        break;
    case WM_LBUTTONUP:
        if (track)
        {
            track->pressed = false;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        break;
    case WM_NCDESTROY:
        RemoveWindowSubclass(hwnd, HoverSubclassProc, uIdSubclass);
        break;
    }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

int ScaleDip(int dip, UINT dpi)
{
    return MulDiv(dip, static_cast<int>(dpi), 96);
}

void DrawThemeSegmentIcon(HDC hdc, int seg, int cx, int cy, int r, COLORREF col)
{
    int strokeW = (std::max)(1, r / 4);
    HPEN pen = CreatePen(PS_SOLID, strokeW, col);
    HBRUSH solidBr = CreateSolidBrush(col);
    HGDIOBJ nullBr = GetStockObject(NULL_BRUSH);
    HGDIOBJ nullPen = GetStockObject(NULL_PEN);

    if (seg == 0)
    {
        // Laptop icon for System
        HGDIOBJ oldP = SelectObject(hdc, pen);
        HGDIOBJ oldB = SelectObject(hdc, solidBr);
        RoundRect(hdc, cx - r * 7 / 10, cy - r * 55 / 100, cx + r * 7 / 10, cy + r * 35 / 100, r / 3, r / 3);
        SelectObject(hdc, nullPen);
        RoundRect(hdc, cx - r, cy + r * 42 / 100, cx + r, cy + r * 66 / 100, r / 4, r / 4);
        SelectObject(hdc, oldB);
        SelectObject(hdc, oldP);
    }
    else if (seg == 1)
    {
        // Sun icon for Light
        HGDIOBJ oldP = SelectObject(hdc, pen);
        HGDIOBJ oldB = SelectObject(hdc, nullBr);
        int sr = (std::max)(2, r * 40 / 100);
        Ellipse(hdc, cx - sr, cy - sr, cx + sr + 1, cy + sr + 1);
        constexpr double kCos45 = 0.70710678;
        int r1 = r * 66 / 100;
        int r2 = r * 95 / 100;
        const double dirs[8][2] = {
            { 1, 0 }, { kCos45, kCos45 }, { 0, 1 }, { -kCos45, kCos45 },
            { -1, 0 }, { -kCos45, -kCos45 }, { 0, -1 }, { kCos45, -kCos45 }
        };
        for (const auto& d : dirs)
        {
            MoveToEx(hdc, cx + static_cast<int>(std::lround(d[0] * r1)), cy + static_cast<int>(std::lround(d[1] * r1)), nullptr);
            LineTo(hdc, cx + static_cast<int>(std::lround(d[0] * r2)), cy + static_cast<int>(std::lround(d[1] * r2)));
        }
        SelectObject(hdc, oldB);
        SelectObject(hdc, oldP);
    }
    else
    {
        // Crescent moon icon for Dark via region diff
        int mr = (std::max)(3, r * 75 / 100);
        HRGN rgnOuter = CreateEllipticRgn(cx - mr, cy - mr, cx + mr + 1, cy + mr + 1);
        HRGN rgnInner = CreateEllipticRgn(cx - mr + r * 45 / 100, cy - mr - r * 28 / 100,
                                          cx + mr + r * 45 / 100 + 1, cy + mr - r * 28 / 100 + 1);
        CombineRgn(rgnOuter, rgnOuter, rgnInner, RGN_DIFF);
        FillRgn(hdc, rgnOuter, solidBr);
        DeleteObject(rgnInner);
        DeleteObject(rgnOuter);
    }

    DeleteObject(solidBr);
    DeleteObject(pen);
}
} // namespace

struct SettingsWindow::Impl
{
    SettingsUiCallbacks cb;
    HWND hwnd = nullptr;
    HINSTANCE hInst = nullptr;
    UINT dpi = 96;
    bool elevated = false;
    bool updatingControls = false;
    bool uiIsLight = false;

    HICON appIcon48 = nullptr;
    HICON appIcon16 = nullptr;
    HBRUSH bgBrush = nullptr;
    HBRUSH cardBrush = nullptr;
    HBRUSH comboBrush = nullptr;

    HFONT fontTitle = nullptr;
    HFONT fontSection = nullptr;
    HFONT fontBody = nullptr;
    HFONT fontBodyBold = nullptr;
    HFONT fontSmall = nullptr;

    AppConfig loadedBaseline;
    std::wstring statusText = L"就绪 · 修改后点击「应用并保存」";
    bool statusIsError = false;

    bool chkAutostart = false;
    bool chkIgnoreFullscreen = true;
    bool chkApplyDialogs = true;
    bool chkDebugLog = false;
    bool chkLightClear = true;
    // The "light" slider edits a different value depending on chkLightClear; keep both.
    int lightUniformPct = 68; // uniform mode: whole-window opacity (35-92)
    int lightClearPct = 28;   // clear mode: white background kept (5-60)
    // Brightness slider edits the dark or light surface value of the scheme it was loaded for.
    bool brightnessIsLight = false;

    int selectedSeg = 0; // 0 = System, 1 = Light, 2 = Dark
    double animSegPos = 0.0;
    int hoverSeg = -1;
    bool draggingPill = false;
    bool dragMoved = false;
    int dragStartX = 0;

    std::vector<HoverTrack> hoverTracks;

    glassui::DibCanvas bgCanvas;
    glassui::DibCanvas frameCanvas;
    glassui::Backdrop backdrop;
    bool bgDirty = true;
    int bgW = 0;
    int bgH = 0;

    const UiPalette& Pal() const { return uiIsLight ? kLightPalette : kDarkPalette; }

    explicit Impl(SettingsUiCallbacks callbacks)
        : cb(std::move(callbacks))
        , elevated(IsCurrentProcessElevated())
        , uiIsLight(false)
    {
        RebuildBrushes();
    }

    ~Impl()
    {
        DestroyFonts();
        if (appIcon48) DestroyIcon(appIcon48);
        if (appIcon16) DestroyIcon(appIcon16);
        if (bgBrush) DeleteObject(bgBrush);
        if (cardBrush) DeleteObject(cardBrush);
        if (comboBrush) DeleteObject(comboBrush);
    }

    void RebuildBrushes()
    {
        const UiPalette& p = Pal();
        if (bgBrush) DeleteObject(bgBrush);
        if (cardBrush) DeleteObject(cardBrush);
        if (comboBrush) DeleteObject(comboBrush);
        bgBrush = CreateSolidBrush(p.bg);
        cardBrush = CreateSolidBrush(p.cardBg);
        comboBrush = CreateSolidBrush(p.comboBg);
    }

    void ApplyUiTheme(bool light, bool redraw = true)
    {
        bool changed = (uiIsLight != light);
        uiIsLight = light;
        if (changed)
        {
            RebuildBrushes();
            bgDirty = true;
        }

        if (hwnd && IsWindow(hwnd))
        {
            BOOL dark = light ? FALSE : TRUE;
            DwmSetWindowAttribute(hwnd, kDwmUseImmersiveDarkMode, &dark, sizeof(dark));
            SetClassLongPtrW(hwnd, GCLP_HBRBACKGROUND, reinterpret_cast<LONG_PTR>(bgBrush));

            const wchar_t* cmbTheme = light ? L"CFD" : L"DarkMode_CFD";
            const wchar_t* sldTheme = light ? L"Explorer" : L"DarkMode_Explorer";
            HWND hMode = GetDlgItem(hwnd, kCmbGlassMode);
            HWND hWall = GetDlgItem(hwnd, kCmbWallpaperSource);
            if (hMode) SetWindowTheme(hMode, cmbTheme, nullptr);
            if (hWall) SetWindowTheme(hWall, cmbTheme, nullptr);
            const int sliders[] = {
                kSldCornerRadius, kSldFocusedBg, kSldUnfocusedBg, kSldLightOpacity,
                kSldTintOpacity, kSldBlurRadius, kSldSaturation, kSldDarkBaseMix, kSldLightBaseMix,
                kSldBrightness
            };
            for (int id : sliders)
            {
                HWND hs = GetDlgItem(hwnd, id);
                if (hs) SetWindowTheme(hs, sldTheme, nullptr);
            }

            if (redraw && changed)
            {
                RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
            }
        }
    }

    RECT ThemePillRect() const
    {
        return RECT{ S(400), S(230), S(748), S(264) };
    }

    int SegmentFromPoint(int x) const
    {
        RECT pr = ThemePillRect();
        int pad = S(4);
        int innerL = pr.left + pad;
        int innerW = (std::max)(3L, (pr.right - pr.left) - pad * 2);
        int seg = ((x - innerL) * 3) / innerW;
        return std::clamp(seg, 0, 2);
    }

    int S(int dip) const { return ScaleDip(dip, dpi); }

    void DestroyFonts()
    {
        auto del = [](HFONT& f) {
            if (f) { DeleteObject(f); f = nullptr; }
        };
        del(fontTitle);
        del(fontSection);
        del(fontBody);
        del(fontBodyBold);
        del(fontSmall);
    }

    void CreateFonts()
    {
        DestroyFonts();
        auto mk = [&](int heightDip, int weight) -> HFONT {
            return CreateFontW(
                -S(heightDip), 0, 0, 0, weight,
                FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei UI");
        };
        fontTitle = mk(20, FW_SEMIBOLD);
        fontSection = mk(14, FW_SEMIBOLD);
        fontBody = mk(13, FW_NORMAL);
        fontBodyBold = mk(13, FW_SEMIBOLD);
        fontSmall = mk(12, FW_NORMAL);
    }

    void LoadIcons()
    {
        if (appIcon48) { DestroyIcon(appIcon48); appIcon48 = nullptr; }
        if (appIcon16) { DestroyIcon(appIcon16); appIcon16 = nullptr; }
        HMODULE mod = GetModuleHandleW(nullptr);
        appIcon48 = static_cast<HICON>(LoadImageW(
            mod, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, S(48), S(48), LR_DEFAULTCOLOR));
        appIcon16 = static_cast<HICON>(LoadImageW(
            mod, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, S(16), S(16), LR_DEFAULTCOLOR));
        if (hwnd && appIcon16)
        {
            SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(appIcon16));
        }
        if (hwnd && appIcon48)
        {
            SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(appIcon48));
        }
    }

    void RegisterHover(HWND ctrl)
    {
        hoverTracks.push_back(HoverTrack{ ctrl, false, false });
    }

    void AttachAllSubclasses()
    {
        for (size_t i = 0; i < hoverTracks.size(); ++i)
        {
            SetWindowSubclass(
                hoverTracks[i].hwnd,
                HoverSubclassProc,
                1,
                reinterpret_cast<DWORD_PTR>(&hoverTracks[i]));
        }
    }

    const HoverTrack* FindHover(HWND ctrl) const
    {
        for (const auto& t : hoverTracks)
        {
            if (t.hwnd == ctrl) return &t;
        }
        return nullptr;
    }

    HWND CreateButton(int id, const wchar_t* text, int x, int y, int w, int h)
    {
        HWND ctrl = CreateWindowExW(
            0, L"BUTTON", text,
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
            S(x), S(y), S(w), S(h),
            hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), hInst, nullptr);
        SendMessageW(ctrl, WM_SETFONT, reinterpret_cast<WPARAM>(fontBodyBold), TRUE);
        RegisterHover(ctrl);
        return ctrl;
    }

    HWND CreateCheckbox(int id, const wchar_t* text, int x, int y, int w, int h)
    {
        HWND ctrl = CreateWindowExW(
            0, L"BUTTON", text,
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
            S(x), S(y), S(w), S(h),
            hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), hInst, nullptr);
        SendMessageW(ctrl, WM_SETFONT, reinterpret_cast<WPARAM>(fontBody), TRUE);
        RegisterHover(ctrl);
        return ctrl;
    }

    HWND CreateCombo(int id, int x, int y, int w, int dropH)
    {
        HWND ctrl = CreateWindowExW(
            0, WC_COMBOBOXW, L"",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS,
            S(x), S(y), S(w), S(dropH),
            hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), hInst, nullptr);
        SendMessageW(ctrl, WM_SETFONT, reinterpret_cast<WPARAM>(fontBody), TRUE);
        SetWindowTheme(ctrl, L"DarkMode_CFD", nullptr);
        SetWindowSubclass(ctrl, ComboSubclassProc, 1, reinterpret_cast<DWORD_PTR>(this));
        SendMessageW(ctrl, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), S(22));
        SendMessageW(ctrl, CB_SETITEMHEIGHT, 0, S(24));
        return ctrl;
    }

    HWND CreateSlider(int id, int minVal, int maxVal, int x, int y, int w, int h)
    {
        HWND ctrl = CreateWindowExW(
            0, TRACKBAR_CLASSW, L"",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_HORZ | TBS_NOTICKS,
            S(x), S(y), S(w), S(h),
            hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), hInst, nullptr);
        SetWindowTheme(ctrl, L"DarkMode_Explorer", nullptr);
        SendMessageW(ctrl, TBM_SETRANGE, TRUE, MAKELPARAM(minVal, maxVal));
        SendMessageW(ctrl, TBM_SETPAGESIZE, 0, 5);
        return ctrl;
    }

    HWND CreateValueLabel(int id, int x, int y, int w, int h)
    {
        HWND ctrl = CreateWindowExW(
            0, L"STATIC", L"",
            WS_CHILD | WS_VISIBLE | SS_OWNERDRAW,
            S(x), S(y), S(w), S(h),
            hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), hInst, nullptr);
        SendMessageW(ctrl, WM_SETFONT, reinterpret_cast<WPARAM>(fontBodyBold), TRUE);
        return ctrl;
    }

    void BuildControls()
    {
        CreateFonts();
        LoadIcons();

        // Header buttons
        CreateButton(kBtnTogglePause, L"暂停毛玻璃", 526, 38, 104, 30);
        HWND hAdmin = CreateButton(
            kBtnRestartAdmin,
            elevated ? L"已管理员运行" : L"以管理员重启",
            638, 38, 110, 30);
        if (elevated) EnableWindow(hAdmin, FALSE);

        // Card 1: 启动与常规
        CreateCheckbox(kChkAutostart, L"开机自动启动 (Windows 启动时静默运行到托盘)", 32, 138, 440, 22);
        CreateCheckbox(kChkIgnoreFullscreen, L"忽略全屏窗口", 32, 164, 150, 22);
        CreateCheckbox(kChkApplyDialogs, L"对对话框应用毛玻璃", 210, 164, 200, 22);
        CreateCheckbox(kChkDebugLog, L"调试日志", 440, 164, 130, 22);

        // Card 2: 毛玻璃效果
        CreateCheckbox(kChkLightClear, L"浅色窗口通透 (白底透出壁纸)", 470, 206, 278, 22);
        HWND cbMode = CreateCombo(kCmbGlassMode, 96, 236, 222, 200);
        SendMessageW(cbMode, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"hybrid (智能混合 · 深浅通用)"));
        SendMessageW(cbMode, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"dwm_shared (GPU前景 · 深浅通用)"));
        SendMessageW(cbMode, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"behind (传统背后垫片)"));

        CreateSlider(kSldCornerRadius, 0, 24, 186, 272, 480, 24);
        CreateValueLabel(kValCornerRadius, 674, 272, 74, 24);

        CreateSlider(kSldFocusedBg, 0, 60, 186, 299, 480, 24);
        CreateValueLabel(kValFocusedBg, 674, 299, 74, 24);

        CreateSlider(kSldUnfocusedBg, 0, 60, 186, 326, 480, 24);
        CreateValueLabel(kValUnfocusedBg, 674, 326, 74, 24);

        CreateSlider(kSldLightOpacity, 35, 92, 186, 353, 480, 24);
        CreateValueLabel(kValLightOpacity, 674, 353, 74, 24);

        CreateSlider(kSldTintOpacity, 0, 40, 186, 380, 480, 24);
        CreateValueLabel(kValTintOpacity, 674, 380, 74, 24);

        // Card 3: 壁纸引擎
        HWND cbWall = CreateCombo(kCmbWallpaperSource, 104, 458, 260, 200);
        SendMessageW(cbWall, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"auto (自动 · 兼容动态壁纸)"));
        SendMessageW(cbWall, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"static (仅系统静态壁纸)"));
        SendMessageW(cbWall, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"file (自定义壁纸文件)"));

        CreateSlider(kSldBlurRadius, 4, 48, 186, 493, 480, 24);
        CreateValueLabel(kValBlurRadius, 674, 493, 74, 24);

        CreateSlider(kSldSaturation, 50, 250, 186, 520, 480, 24);
        CreateValueLabel(kValSaturation, 674, 520, 74, 24);

        CreateSlider(kSldDarkBaseMix, 0, 70, 186, 547, 480, 24);
        CreateValueLabel(kValDarkBaseMix, 674, 547, 74, 24);

        CreateSlider(kSldLightBaseMix, 0, 70, 186, 574, 480, 24);
        CreateValueLabel(kValLightBaseMix, 674, 574, 74, 24);

        CreateSlider(kSldBrightness, 30, 200, 186, 601, 480, 24);
        CreateValueLabel(kValBrightness, 674, 601, 74, 24);

        // Footer
        HWND lblStatus = CreateWindowExW(
            0, L"STATIC", statusText.c_str(),
            WS_CHILD | WS_VISIBLE | SS_OWNERDRAW,
            S(16), S(643), S(242), S(28),
            hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kLblStatus)), hInst, nullptr);
        SendMessageW(lblStatus, WM_SETFONT, reinterpret_cast<WPARAM>(fontSmall), TRUE);

        CreateButton(kBtnApplySave, L"应用并保存", 266, 642, 88, 30);
        CreateButton(kBtnRefreshWall, L"刷新壁纸", 360, 642, 74, 30);
        CreateButton(kBtnResetDefault, L"恢复默认", 440, 642, 74, 30);
        CreateButton(kBtnOpenConfig, L"打开配置", 520, 642, 74, 30);
        CreateButton(kBtnHideTray, L"隐藏到托盘", 600, 642, 82, 30);
        CreateButton(kBtnExitApp, L"退出程序", 688, 642, 76, 30);

        AttachAllSubclasses();
    }

    void RelayoutOnDpiChange()
    {
        CreateFonts();
        LoadIcons();

        auto setFont = [&](int id, HFONT f) {
            HWND h = GetDlgItem(hwnd, id);
            if (h && f) SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(f), TRUE);
        };
        auto move = [&](int id, int x, int y, int w, int h) {
            HWND ctrl = GetDlgItem(hwnd, id);
            if (ctrl) SetWindowPos(ctrl, nullptr, S(x), S(y), S(w), S(h), SWP_NOZORDER | SWP_NOACTIVATE);
        };

        move(kBtnTogglePause, 526, 38, 104, 30); setFont(kBtnTogglePause, fontBodyBold);
        move(kBtnRestartAdmin, 638, 38, 110, 30); setFont(kBtnRestartAdmin, fontBodyBold);

        move(kChkAutostart, 32, 138, 440, 22); setFont(kChkAutostart, fontBody);
        move(kChkIgnoreFullscreen, 32, 164, 150, 22); setFont(kChkIgnoreFullscreen, fontBody);
        move(kChkApplyDialogs, 210, 164, 200, 22); setFont(kChkApplyDialogs, fontBody);
        move(kChkDebugLog, 440, 164, 130, 22); setFont(kChkDebugLog, fontBody);
        move(kChkLightClear, 470, 206, 278, 22); setFont(kChkLightClear, fontBody);

        move(kCmbGlassMode, 96, 236, 222, 200); setFont(kCmbGlassMode, fontBody);
        SendMessageW(GetDlgItem(hwnd, kCmbGlassMode), CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), S(22));
        SendMessageW(GetDlgItem(hwnd, kCmbGlassMode), CB_SETITEMHEIGHT, 0, S(24));

        move(kSldCornerRadius, 186, 272, 480, 24);
        move(kValCornerRadius, 674, 272, 74, 24); setFont(kValCornerRadius, fontBodyBold);
        move(kSldFocusedBg, 186, 299, 480, 24);
        move(kValFocusedBg, 674, 299, 74, 24); setFont(kValFocusedBg, fontBodyBold);
        move(kSldUnfocusedBg, 186, 326, 480, 24);
        move(kValUnfocusedBg, 674, 326, 74, 24); setFont(kValUnfocusedBg, fontBodyBold);
        move(kSldLightOpacity, 186, 353, 480, 24);
        move(kValLightOpacity, 674, 353, 74, 24); setFont(kValLightOpacity, fontBodyBold);
        move(kSldTintOpacity, 186, 380, 480, 24);
        move(kValTintOpacity, 674, 380, 74, 24); setFont(kValTintOpacity, fontBodyBold);

        move(kCmbWallpaperSource, 104, 458, 260, 200); setFont(kCmbWallpaperSource, fontBody);
        SendMessageW(GetDlgItem(hwnd, kCmbWallpaperSource), CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), S(22));
        SendMessageW(GetDlgItem(hwnd, kCmbWallpaperSource), CB_SETITEMHEIGHT, 0, S(24));

        move(kSldBlurRadius, 186, 493, 480, 24);
        move(kValBlurRadius, 674, 493, 74, 24); setFont(kValBlurRadius, fontBodyBold);
        move(kSldSaturation, 186, 520, 480, 24);
        move(kValSaturation, 674, 520, 74, 24); setFont(kValSaturation, fontBodyBold);
        move(kSldDarkBaseMix, 186, 547, 480, 24);
        move(kValDarkBaseMix, 674, 547, 74, 24); setFont(kValDarkBaseMix, fontBodyBold);
        move(kSldLightBaseMix, 186, 574, 480, 24);
        move(kValLightBaseMix, 674, 574, 74, 24); setFont(kValLightBaseMix, fontBodyBold);
        move(kSldBrightness, 186, 601, 480, 24);
        move(kValBrightness, 674, 601, 74, 24); setFont(kValBrightness, fontBodyBold);

        move(kLblStatus, 16, 643, 242, 28); setFont(kLblStatus, fontSmall);
        move(kBtnApplySave, 266, 642, 88, 30); setFont(kBtnApplySave, fontBodyBold);
        move(kBtnRefreshWall, 360, 642, 74, 30); setFont(kBtnRefreshWall, fontBodyBold);
        move(kBtnResetDefault, 440, 642, 74, 30); setFont(kBtnResetDefault, fontBodyBold);
        move(kBtnOpenConfig, 520, 642, 74, 30); setFont(kBtnOpenConfig, fontBodyBold);
        move(kBtnHideTray, 600, 642, 82, 30); setFont(kBtnHideTray, fontBodyBold);
        move(kBtnExitApp, 688, 642, 76, 30); setFont(kBtnExitApp, fontBodyBold);
        InvalidateRect(hwnd, nullptr, TRUE);
    }

    int GetSliderPos(int id) const
    {
        HWND h = GetDlgItem(hwnd, id);
        return h ? static_cast<int>(SendMessageW(h, TBM_GETPOS, 0, 0)) : 0;
    }

    void SetSliderPos(int id, int pos)
    {
        HWND h = GetDlgItem(hwnd, id);
        if (h) SendMessageW(h, TBM_SETPOS, TRUE, pos);
    }

    // Light slider: uniform mode = whole-window opacity 35-92%; clear mode = white-bg kept 5-60%.
    void ApplyLightSliderMode()
    {
        HWND h = GetDlgItem(hwnd, kSldLightOpacity);
        if (!h) return;
        if (chkLightClear)
        {
            SendMessageW(h, TBM_SETRANGE, TRUE, MAKELPARAM(5, 60));
            SendMessageW(h, TBM_SETPOS, TRUE, std::clamp(lightClearPct, 5, 60));
        }
        else
        {
            SendMessageW(h, TBM_SETRANGE, TRUE, MAKELPARAM(35, 92));
            SendMessageW(h, TBM_SETPOS, TRUE, std::clamp(lightUniformPct, 35, 92));
        }
        InvalidateRect(h, nullptr, TRUE);
    }

    void UpdateSliderLabels()
    {
        wchar_t buf[64]{};

        int corner = GetSliderPos(kSldCornerRadius);
        swprintf_s(buf, L"%d px", corner);
        SetLabel(kValCornerRadius, buf);

        int fbg = GetSliderPos(kSldFocusedBg);
        swprintf_s(buf, L"%d%%", fbg);
        SetLabel(kValFocusedBg, buf);

        int ubg = GetSliderPos(kSldUnfocusedBg);
        swprintf_s(buf, L"%d%%", ubg);
        SetLabel(kValUnfocusedBg, buf);

        int lightOp = GetSliderPos(kSldLightOpacity);
        swprintf_s(buf, L"%d%%", lightOp);
        SetLabel(kValLightOpacity, buf);

        int tint = GetSliderPos(kSldTintOpacity);
        swprintf_s(buf, L"%d%%", tint);
        SetLabel(kValTintOpacity, buf);

        int blur = GetSliderPos(kSldBlurRadius);
        swprintf_s(buf, L"%d px", blur);
        SetLabel(kValBlurRadius, buf);

        int sat = GetSliderPos(kSldSaturation);
        swprintf_s(buf, L"%.2f", static_cast<double>(sat) / 100.0);
        SetLabel(kValSaturation, buf);

        int darkMix = GetSliderPos(kSldDarkBaseMix);
        swprintf_s(buf, L"%d%%", darkMix);
        SetLabel(kValDarkBaseMix, buf);

        int lightMix = GetSliderPos(kSldLightBaseMix);
        swprintf_s(buf, L"%d%%", lightMix);
        SetLabel(kValLightBaseMix, buf);

        int bright = GetSliderPos(kSldBrightness);
        swprintf_s(buf, L"%d%%", bright);
        SetLabel(kValBrightness, buf);
    }

    void LoadConfigIntoControls(const AppConfig& cfg)
    {
        updatingControls = true;

        chkAutostart = IsAutostartEnabled();
        chkIgnoreFullscreen = cfg.ignoreFullscreen;
        chkApplyDialogs = cfg.applyToDialogs;
        chkDebugLog = cfg.debugLog;
        chkLightClear = cfg.keying.lightClear;
        lightUniformPct = std::clamp(static_cast<int>(std::lround(cfg.focused.lightBgOpacity * 100.0)), 35, 92);
        lightClearPct = std::clamp(static_cast<int>(std::lround(cfg.focused.lightClearBgOpacity * 100.0)), 5, 60);

        int modeIdx = 0;
        if (cfg.mode == GlassMode::DwmShared) modeIdx = 1;
        else if (cfg.mode == GlassMode::Behind) modeIdx = 2;
        SendMessageW(GetDlgItem(hwnd, kCmbGlassMode), CB_SETCURSEL, modeIdx, 0);

        int segIdx = 0;
        if (cfg.keying.theme == ThemePolicy::Light) segIdx = 1;
        else if (cfg.keying.theme == ThemePolicy::Dark) segIdx = 2;
        selectedSeg = segIdx;
        if (!draggingPill) animSegPos = static_cast<double>(segIdx);
        ApplyUiTheme(ResolveSchemeIsLight(cfg.keying.theme), true);

        int wallIdx = 0;
        std::string srcLow = ToLowerAscii(cfg.wallpaper.source);
        if (srcLow == "static") wallIdx = 1;
        else if (srcLow == "file") wallIdx = 2;
        SendMessageW(GetDlgItem(hwnd, kCmbWallpaperSource), CB_SETCURSEL, wallIdx, 0);

        SetSliderPos(kSldCornerRadius, std::clamp(static_cast<int>(std::lround(cfg.cornerRadiusDip)), 0, 24));
        SetSliderPos(kSldFocusedBg, std::clamp(static_cast<int>(std::lround(cfg.focused.bgOpacity * 100.0)), 0, 60));
        SetSliderPos(kSldUnfocusedBg, std::clamp(static_cast<int>(std::lround(cfg.unfocused.bgOpacity * 100.0)), 0, 60));
        ApplyLightSliderMode();
        SetSliderPos(kSldTintOpacity, std::clamp(static_cast<int>(std::lround(cfg.focused.tintOpacity * 100.0)), 0, 40));

        SetSliderPos(kSldBlurRadius, std::clamp(cfg.wallpaper.blurRadius, 4, 48));
        SetSliderPos(kSldSaturation, std::clamp(static_cast<int>(std::lround(cfg.wallpaper.saturation * 100.0)), 50, 250));
        SetSliderPos(kSldDarkBaseMix, std::clamp(static_cast<int>(std::lround(cfg.wallpaper.darkBaseMix * 100.0)), 0, 70));
        SetSliderPos(kSldLightBaseMix, std::clamp(static_cast<int>(std::lround(cfg.wallpaper.lightBaseMix * 100.0)), 0, 70));
        {
            bool bl = ResolveSchemeIsLight(cfg.keying.theme);
            if (bl != brightnessIsLight)
            {
                brightnessIsLight = bl;
                bgDirty = true; // label text "(深色)/(浅色)" lives in the background canvas
            }
            double bv = bl ? cfg.wallpaper.lightBrightness : cfg.wallpaper.darkBrightness;
            SetSliderPos(kSldBrightness, std::clamp(static_cast<int>(std::lround(bv * 100.0)), 30, 200));
        }

        UpdateSliderLabels();
        updatingControls = false;

        InvalidateRect(GetDlgItem(hwnd, kChkAutostart), nullptr, FALSE);
        InvalidateRect(GetDlgItem(hwnd, kChkIgnoreFullscreen), nullptr, FALSE);
        InvalidateRect(GetDlgItem(hwnd, kChkApplyDialogs), nullptr, FALSE);
        InvalidateRect(GetDlgItem(hwnd, kChkDebugLog), nullptr, FALSE);
        InvalidateRect(GetDlgItem(hwnd, kChkLightClear), nullptr, FALSE);
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    AppConfig ReadControlsIntoConfig() const
    {
        AppConfig cfg = cb.getConfig ? cb.getConfig() : AppConfig::Default();

        cfg.ignoreFullscreen = chkIgnoreFullscreen;
        cfg.applyToDialogs = chkApplyDialogs;
        cfg.debugLog = chkDebugLog;
        cfg.keying.lightClear = chkLightClear;
        if (chkLightClear)
        {
            int clearPct = GetSliderPos(kSldLightOpacity);
            cfg.focused.lightClearBgOpacity = static_cast<double>(clearPct) / 100.0;
            cfg.unfocused.lightClearBgOpacity = static_cast<double>((std::max)(0, clearPct - 4)) / 100.0;
        }

        LRESULT modeSel = SendMessageW(GetDlgItem(hwnd, kCmbGlassMode), CB_GETCURSEL, 0, 0);
        if (modeSel == 1) cfg.mode = GlassMode::DwmShared;
        else if (modeSel == 2) cfg.mode = GlassMode::Behind;
        else cfg.mode = GlassMode::Hybrid;

        if (selectedSeg == 1) cfg.keying.theme = ThemePolicy::Light;
        else if (selectedSeg == 2) cfg.keying.theme = ThemePolicy::Dark;
        else cfg.keying.theme = ThemePolicy::Auto;

        LRESULT wallSel = SendMessageW(GetDlgItem(hwnd, kCmbWallpaperSource), CB_GETCURSEL, 0, 0);
        if (wallSel == 1) cfg.wallpaper.source = "static";
        else if (wallSel == 2) cfg.wallpaper.source = "file";
        else cfg.wallpaper.source = "auto";

        cfg.cornerRadiusDip = static_cast<float>(GetSliderPos(kSldCornerRadius));

        double fbg = static_cast<double>(GetSliderPos(kSldFocusedBg)) / 100.0;
        double ubg = static_cast<double>(GetSliderPos(kSldUnfocusedBg)) / 100.0;
        cfg.keying.focusedBgOpacity = fbg;
        cfg.focused.bgOpacity = fbg;
        cfg.keying.unfocusedBgOpacity = ubg;
        cfg.unfocused.bgOpacity = ubg;

        int lightPct = chkLightClear ? lightUniformPct : GetSliderPos(kSldLightOpacity);
        double flbg = static_cast<double>(lightPct) / 100.0;
        int baselineLightPct = static_cast<int>(std::lround(loadedBaseline.focused.lightBgOpacity * 100.0));
        cfg.keying.focusedLightBgOpacity = flbg;
        cfg.focused.lightBgOpacity = flbg;
        if (lightPct != baselineLightPct)
        {
            double ulbg = std::clamp(flbg - 0.04, 0.30, 0.92);
            cfg.keying.unfocusedLightBgOpacity = ulbg;
            cfg.unfocused.lightBgOpacity = ulbg;
            int behindAlpha = std::clamp(static_cast<int>(std::lround(flbg * 255.0)), 90, 240);
            cfg.focused.lightBehindOpacity = behindAlpha;
            cfg.unfocused.lightBehindOpacity = std::clamp(behindAlpha - 10, 80, 240);
        }

        double tint = static_cast<double>(GetSliderPos(kSldTintOpacity)) / 100.0;
        int baselineTint = static_cast<int>(std::lround(loadedBaseline.focused.tintOpacity * 100.0));
        if (GetSliderPos(kSldTintOpacity) != baselineTint)
        {
            cfg.focused.tintOpacity = tint;
            cfg.unfocused.tintOpacity = (std::max)(0.0, tint - 0.02);
        }
        else
        {
            cfg.focused.tintOpacity = tint;
        }

        cfg.wallpaper.blurRadius = GetSliderPos(kSldBlurRadius);
        cfg.wallpaper.saturation = static_cast<double>(GetSliderPos(kSldSaturation)) / 100.0;
        cfg.wallpaper.darkBaseMix = static_cast<double>(GetSliderPos(kSldDarkBaseMix)) / 100.0;
        cfg.wallpaper.lightBaseMix = static_cast<double>(GetSliderPos(kSldLightBaseMix)) / 100.0;
        (brightnessIsLight ? cfg.wallpaper.lightBrightness : cfg.wallpaper.darkBrightness) =
            static_cast<double>(GetSliderPos(kSldBrightness)) / 100.0;

        return cfg;
    }

    void SetStatus(const std::wstring& msg, bool isError = false)
    {
        statusText = msg;
        statusIsError = isError;
        HWND lbl = GetDlgItem(hwnd, kLblStatus);
        if (lbl)
        {
            SetWindowTextW(lbl, statusText.c_str());
            InvalidateRect(lbl, nullptr, FALSE);
        }
        SetTimer(hwnd, kTimerClearStatus, 6000, nullptr);
    }

    void UpdatePauseButtonText()
    {
        bool paused = cb.isPaused ? cb.isPaused() : false;
        SetDlgItemTextW(hwnd, kBtnTogglePause, paused ? L"恢复毛玻璃" : L"暂停毛玻璃");
        InvalidateRect(GetDlgItem(hwnd, kBtnTogglePause), nullptr, FALSE);
    }

    bool* GetCheckboxStatePtr(int id)
    {
        switch (id)
        {
        case kChkAutostart: return &chkAutostart;
        case kChkIgnoreFullscreen: return &chkIgnoreFullscreen;
        case kChkApplyDialogs: return &chkApplyDialogs;
        case kChkDebugLog: return &chkDebugLog;
        case kChkLightClear: return &chkLightClear;
        default: return nullptr;
        }
    }

    void DrawThemePillSwitch(glassui::DibCanvas& cv)
    {
        const UiPalette& p = Pal();
        RECT pr = ThemePillRect();
        glassui::RectF track = glassui::ToRectF(pr);
        float trackRad = (track.y1 - track.y0) * 0.5f;
        glassui::DrawGlassInset(cv, track, trackRad, uiIsLight);

        const int pad = S(4);
        const int innerL = pr.left + pad;
        const int innerT = pr.top + pad;
        const int innerB = pr.bottom - pad;
        const double segW = static_cast<double>((pr.right - pr.left) - pad * 2) / 3.0;
        const float segRad = static_cast<float>(innerB - innerT) * 0.5f;

        if (hoverSeg >= 0 && hoverSeg <= 2 && hoverSeg != selectedSeg && !draggingPill)
        {
            int hl = innerL + static_cast<int>(std::lround(hoverSeg * segW));
            int hr = innerL + static_cast<int>(std::lround((hoverSeg + 1) * segW));
            glassui::FillGradient(cv,
                glassui::RectF{ static_cast<float>(hl + 1), static_cast<float>(innerT + 1), static_cast<float>(hr - 1), static_cast<float>(innerB - 1) },
                segRad, glassui::Rgba(255, 255, 255, uiIsLight ? 0.42f : 0.10f), glassui::Rgba(255, 255, 255, uiIsLight ? 0.22f : 0.05f));
        }

        double clampedPos = std::clamp(animSegPos, 0.0, 2.0);
        int thumbL = innerL + static_cast<int>(std::lround(clampedPos * segW));
        int thumbR = innerL + static_cast<int>(std::lround((clampedPos + 1.0) * segW));
        glassui::RectF thumb{ static_cast<float>(thumbL), static_cast<float>(innerT), static_cast<float>(thumbR), static_cast<float>(innerB) };
        glassui::DrawShadow(cv, thumb, segRad, 2.0f, 8.0f, uiIsLight ? 0.22f : 0.45f,
                            uiIsLight ? 30.0f : 0.0f, uiIsLight ? 41.0f : 0.0f, uiIsLight ? 59.0f : 0.0f);
        if (uiIsLight)
        {
            glassui::FillGradient(cv, thumb, segRad, glassui::Rgba(255, 255, 255, 0.98f), glassui::Rgba(236, 244, 252, 0.92f));
        }
        else
        {
            glassui::FillGradient(cv, thumb, segRad, glassui::Rgba(92, 120, 170, 0.95f), glassui::Rgba(58, 80, 124, 0.92f));
        }
        glassui::StrokeGradient(cv, thumb, segRad, 1.0f, 0.0f, glassui::Rgba(255, 255, 255, uiIsLight ? 1.0f : 0.45f),
                                glassui::Rgba(255, 255, 255, uiIsLight ? 0.55f : 0.14f), glassui::Rgba(255, 255, 255, uiIsLight ? 0.85f : 0.28f));
        glassui::Color acc = glassui::FromRef(p.accent, 0.55f);
        glassui::StrokeGradient(cv, thumb, segRad, 1.0f, 1.0f, acc, glassui::Rgba(acc.r, acc.g, acc.b, 0.25f), acc);

        const wchar_t* labels[3] = { L"自动", L"浅色", L"深色" };
        for (int i = 0; i < 3; ++i)
        {
            int sl = innerL + static_cast<int>(std::lround(i * segW));
            int sr = innerL + static_cast<int>(std::lround((i + 1) * segW));
            bool active = (std::abs(clampedPos - static_cast<double>(i)) < 0.5);
            COLORREF fg = active ? p.pillActiveText : p.pillIdleText;
            SelectObject(cv.dc, active ? fontBodyBold : fontBody);
            SetTextColor(cv.dc, fg);

            RECT measure{ 0, 0, S(100), S(24) };
            DrawTextW(cv.dc, labels[i], -1, &measure, DT_LEFT | DT_SINGLELINE | DT_CALCRECT);
            int txtW = measure.right - measure.left;
            int iconSz = S(13);
            int gap = S(6);
            int totalW = iconSz + gap + txtW;
            int startX = sl + ((sr - sl) - totalW) / 2;
            int cy = (innerT + innerB) / 2;

            DrawThemeSegmentIcon(cv.dc, i, startX + iconSz / 2, cy, iconSz / 2, fg);
            RECT txtRc{ startX + iconSz + gap, innerT, startX + totalW + S(4), innerB };
            DrawTextW(cv.dc, labels[i], -1, &txtRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }
    }

    void SelectThemeSegment(int seg)
    {
        seg = std::clamp(seg, 0, 2);
        selectedSeg = seg;
        SetTimer(hwnd, kTimerThemeAnim, 16, nullptr);

        ThemePolicy policy = ThemePolicy::Auto;
        if (seg == 1) policy = ThemePolicy::Light;
        else if (seg == 2) policy = ThemePolicy::Dark;

        AppConfig nextCfg = ReadControlsIntoConfig();
        ApplyThemeSchemePreset(nextCfg, policy);
        loadedBaseline = nextCfg;
        LoadConfigIntoControls(nextCfg);

        if (cb.applyAndSaveConfig)
        {
            std::string err;
            if (cb.applyAndSaveConfig(nextCfg, &err))
            {
                if (seg == 1) SetStatus(L"已切换至浅色毛玻璃预设方案并应用");
                else if (seg == 2) SetStatus(L"已切换至深色毛玻璃预设方案并应用");
                else SetStatus(IsSystemLightTheme()
                    ? L"已切换至自动方案 (逐窗口识别深浅，当前系统: 浅色)"
                    : L"已切换至自动方案 (逐窗口识别深浅，当前系统: 深色)");
            }
            else
            {
                SetStatus(L"保存方案失败: " + Utf8ToWide(err), true);
            }
        }
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    // ---------------- GlassUI composition ----------------
    void UpdateCaptionColor()
    {
        if (!hwnd || !IsWindow(hwnd) || !bgCanvas.px) return;
        COLORREF a = bgCanvas.PixelRef(bgW / 4, 1);
        COLORREF b = bgCanvas.PixelRef(bgW / 2, 1);
        COLORREF c = bgCanvas.PixelRef(bgW * 3 / 4, 1);
        COLORREF cap = RGB((GetRValue(a) + GetRValue(b) + GetRValue(c)) / 3,
                           (GetGValue(a) + GetGValue(b) + GetGValue(c)) / 3,
                           (GetBValue(a) + GetBValue(b) + GetBValue(c)) / 3);
        constexpr DWORD kDwmBorderColor = 34;
        constexpr DWORD kDwmCaptionColor = 35;
        constexpr DWORD kDwmTextColor = 36;
        COLORREF txt = Pal().text;
        DwmSetWindowAttribute(hwnd, kDwmCaptionColor, &cap, sizeof(cap));
        DwmSetWindowAttribute(hwnd, kDwmBorderColor, &cap, sizeof(cap));
        DwmSetWindowAttribute(hwnd, kDwmTextColor, &txt, sizeof(txt));
    }

    void DrawBadge(glassui::DibCanvas& cv, const RECT& rc, const glassui::Color& tint, COLORREF textCol, const wchar_t* text)
    {
        glassui::DrawTintPill(cv, glassui::ToRectF(rc), tint, uiIsLight);
        HGDIOBJ oldFont = SelectObject(cv.dc, fontSmall);
        SetBkMode(cv.dc, TRANSPARENT);
        SetTextColor(cv.dc, textCol);
        RECT t = rc;
        DrawTextW(cv.dc, text, -1, &t, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SelectObject(cv.dc, oldFont);
    }

    void RebuildBg(int cw, int ch)
    {
        if (cw <= 0 || ch <= 0) return;
        const UiPalette& p = Pal();
        bgCanvas.Resize(cw, ch);
        backdrop.Render(bgCanvas, uiIsLight);
        bgW = cw;
        bgH = ch;
        bgDirty = false;

        const float left = static_cast<float>(S(16));
        const float right = static_cast<float>(cw - S(16));
        const float rad = static_cast<float>(S(14));
        auto card = [&](int t, int b) {
            glassui::DrawGlassCard(bgCanvas, glassui::RectF{ left, static_cast<float>(S(t)), right, static_cast<float>(S(b)) }, rad, uiIsLight);
        };
        card(12, 94);
        card(104, 190);
        card(200, 412);
        card(422, 631);

        HDC dc = bgCanvas.dc;
        SetBkMode(dc, TRANSPARENT);
        if (appIcon48)
        {
            DrawIconEx(dc, S(32), S(29), appIcon48, S(48), S(48), 0, nullptr, DI_NORMAL);
        }

        HGDIOBJ oldFont = SelectObject(dc, fontTitle);
        SetTextColor(dc, p.text);
        const wchar_t* titleStr = L"TranslucentWindowsNew";
        RECT rcTitle{ S(92), S(22), S(460), S(50) };
        DrawTextW(dc, titleStr, -1, &rcTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_CALCRECT);
        RECT rcTitleDraw{ S(92), S(22), rcTitle.right, S(50) };
        DrawTextW(dc, titleStr, -1, &rcTitleDraw, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        DrawBadge(bgCanvas, RECT{ rcTitle.right + S(10), S(26), rcTitle.right + S(54), S(46) },
                  glassui::FromRef(p.accent), p.accent, L"v2.0");

        auto drawSection = [&](int yDip, const wchar_t* title) {
            glassui::RectF bar{ static_cast<float>(S(32)), static_cast<float>(S(yDip + 2)),
                                static_cast<float>(S(32) + (std::max)(2, S(3))), static_cast<float>(S(yDip + 16)) };
            glassui::FillGradient(bgCanvas, bar, (bar.x1 - bar.x0) * 0.5f,
                                  glassui::FromRef(p.accentHover, 1.0f), glassui::FromRef(p.accent, 1.0f));
            SelectObject(dc, fontSection);
            SetTextColor(dc, p.text);
            RECT rc{ S(43), S(yDip), S(300), S(yDip + 20) };
            DrawTextW(dc, title, -1, &rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        };
        drawSection(113, L"启动与常规");
        drawSection(209, L"毛玻璃效果");
        drawSection(431, L"壁纸引擎");

        auto drawLabel = [&](int xDip, int yDip, int wDip, int hDip, const wchar_t* text, COLORREF col) {
            SelectObject(dc, fontBody);
            SetTextColor(dc, col);
            RECT rc{ S(xDip), S(yDip), S(xDip + wDip), S(yDip + hDip) };
            DrawTextW(dc, text, -1, &rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        };
        drawLabel(32, 236, 62, 24, L"玻璃模式", p.muted);
        drawLabel(332, 236, 64, 24, L"主题方案", p.muted);
        drawLabel(32, 272, 148, 24, L"圆角半径 (0-24)", p.text);
        drawLabel(32, 299, 148, 24, L"深色背景保留度", p.text);
        drawLabel(32, 326, 148, 24, L"失焦背景保留度", p.text);
        drawLabel(32, 353, 148, 24, chkLightClear ? L"浅色白底保留度" : L"浅色窗口不透明度", p.text);
        drawLabel(32, 380, 148, 24, L"着色浓度", p.text);
        drawLabel(32, 458, 68, 24, L"壁纸来源", p.muted);
        drawLabel(32, 493, 148, 24, L"模糊半径 (4-48)", p.text);
        drawLabel(32, 520, 148, 24, L"色彩饱和度", p.text);
        drawLabel(32, 547, 148, 24, L"深色底色混合", p.text);
        drawLabel(32, 574, 148, 24, L"浅色底色混合", p.text);
        drawLabel(32, 601, 148, 24, brightnessIsLight ? L"玻璃亮度 (浅色)" : L"玻璃亮度 (深色)", p.text);
        SelectObject(dc, oldFont);

        UpdateCaptionColor();
    }

    const glassui::DibCanvas& Bg()
    {
        RECT cl{};
        GetClientRect(hwnd, &cl);
        int cw = cl.right - cl.left;
        int ch = cl.bottom - cl.top;
        if (bgDirty || bgW != cw || bgH != ch || !bgCanvas.px)
        {
            RebuildBg(cw, ch);
        }
        return bgCanvas;
    }

    bool SliceFor(HWND ctrl, glassui::DibCanvas& out)
    {
        RECT r{};
        if (!ctrl || !GetWindowRect(ctrl, &r)) return false;
        POINT tl{ r.left, r.top };
        ScreenToClient(hwnd, &tl);
        const glassui::DibCanvas& bg = Bg();
        if (!bg.px) return false;
        out.CopyFrom(bg, tl.x, tl.y, r.right - r.left, r.bottom - r.top);
        return out.px != nullptr;
    }

    void SetLabel(int id, const wchar_t* text)
    {
        HWND h = GetDlgItem(hwnd, id);
        if (!h) return;
        SetWindowTextW(h, text);
        InvalidateRect(h, nullptr, FALSE);
    }

    void HandlePaint(HDC hdc)
    {
        RECT client{};
        GetClientRect(hwnd, &client);
        int cw = client.right - client.left;
        int ch = client.bottom - client.top;
        if (cw <= 0 || ch <= 0) return;

        const glassui::DibCanvas& bg = Bg();
        if (!bg.px) return;
        frameCanvas.CopyAll(bg);

        const UiPalette& p = Pal();
        HDC dc = frameCanvas.dc;
        SetBkMode(dc, TRANSPARENT);

        const bool paused = cb.isPaused ? cb.isPaused() : false;
        if (paused)
        {
            DrawBadge(frameCanvas, RECT{ S(92), S(55), S(152), S(77) }, glassui::Rgba(245, 158, 11, 1.0f), p.pauseText, L"已暂停");
        }
        else
        {
            DrawBadge(frameCanvas, RECT{ S(92), S(55), S(152), S(77) }, glassui::Rgba(16, 185, 129, 1.0f), p.runText, L"运行中");
        }

        if (elevated)
        {
            DrawBadge(frameCanvas, RECT{ S(160), S(55), S(226), S(77) }, glassui::FromRef(p.accent), p.accent, L"管理员");
        }
        else
        {
            DrawBadge(frameCanvas, RECT{ S(160), S(55), S(234), S(77) }, glassui::Rgba(100, 116, 139, 1.0f), p.muted, L"普通权限");
        }

        ManagerStats st = cb.getStats ? cb.getStats() : ManagerStats{};
        wchar_t statsBuf[160]{};
        swprintf_s(
            statsBuf,
            L"深色: %zu  ·  浅色: %zu  ·  动态壁纸: %s",
            st.dwmSharedDarkCount + st.behindDarkCount,
            st.dwmSharedLightCount + st.behindLightCount,
            st.liveWallpaper ? L"开" : L"关");
        HGDIOBJ oldFont = SelectObject(dc, fontSmall);
        SetTextColor(dc, p.muted);
        RECT rcStats{ S(244), S(55), S(518), S(77) };
        DrawTextW(dc, statsBuf, -1, &rcStats, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        std::wstring wallHint = L"实时适配系统壁纸与 Wallpaper Engine 动态壁纸";
        if (!loadedBaseline.wallpaper.file.empty() && ToLowerAscii(loadedBaseline.wallpaper.source) == "file")
        {
            wallHint = L"当前文件: " + Utf8ToWide(loadedBaseline.wallpaper.file);
        }
        RECT rcWallHint{ S(376), S(458), S(748), S(482) };
        DrawTextW(dc, wallHint.c_str(), -1, &rcWallHint, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        DrawThemePillSwitch(frameCanvas);
        SelectObject(dc, oldFont);

        frameCanvas.Present(hdc, 0, 0);
    }

    // ---------------- GlassUI owner-drawn controls ----------------
    void DrawOwnerStatic(const DRAWITEMSTRUCT* dis)
    {
        const UiPalette& p = Pal();
        glassui::DibCanvas c;
        if (!SliceFor(dis->hwndItem, c)) return;
        wchar_t text[256]{};
        GetWindowTextW(dis->hwndItem, text, ARRAYSIZE(text));
        SetBkMode(c.dc, TRANSPARENT);
        RECT rc{ 0, 0, c.w, c.h };
        if (dis->CtlID == kLblStatus)
        {
            SelectObject(c.dc, fontSmall);
            SetTextColor(c.dc, statusIsError ? p.dangerText : p.statusOkText);
            DrawTextW(c.dc, text, -1, &rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
        else
        {
            SelectObject(c.dc, fontBodyBold);
            SetTextColor(c.dc, p.accent);
            DrawTextW(c.dc, text, -1, &rc, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        }
        c.Present(dis->hDC, 0, 0);
    }

    void DrawOwnerCheckbox(const DRAWITEMSTRUCT* dis)
    {
        const UiPalette& p = Pal();
        glassui::DibCanvas c;
        if (!SliceFor(dis->hwndItem, c)) return;
        bool* statePtr = GetCheckboxStatePtr(static_cast<int>(dis->CtlID));
        bool checked = statePtr ? *statePtr : false;
        const HoverTrack* tr = FindHover(dis->hwndItem);
        bool hovered = tr && tr->hovered;
        bool disabled = (dis->itemState & ODS_DISABLED) != 0;

        float boxSz = static_cast<float>(S(18));
        float boxY = (static_cast<float>(c.h) - boxSz) * 0.5f;
        glassui::RectF box{ static_cast<float>(S(1)), boxY, static_cast<float>(S(1)) + boxSz, boxY + boxSz };
        glassui::DrawGlassCheckbox(c, box, uiIsLight, checked, hovered, disabled, glassui::FromRef(p.accent));

        wchar_t text[256]{};
        GetWindowTextW(dis->hwndItem, text, ARRAYSIZE(text));
        RECT txtRc{ static_cast<LONG>(box.x1) + S(9), 0, c.w, c.h };
        SelectObject(c.dc, fontBody);
        SetBkMode(c.dc, TRANSPARENT);
        SetTextColor(c.dc, disabled ? p.muted : p.text);
        DrawTextW(c.dc, text, -1, &txtRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        c.Present(dis->hDC, 0, 0);
    }

    void DrawOwnerButton(const DRAWITEMSTRUCT* dis)
    {
        const UiPalette& p = Pal();
        glassui::DibCanvas c;
        if (!SliceFor(dis->hwndItem, c)) return;

        glassui::GlassButtonKind kind = glassui::GlassButtonKind::Secondary;
        if (dis->CtlID == kBtnApplySave) kind = glassui::GlassButtonKind::Primary;
        else if (dis->CtlID == kBtnExitApp) kind = glassui::GlassButtonKind::Danger;

        const HoverTrack* tr = FindHover(dis->hwndItem);
        bool disabled = (dis->itemState & ODS_DISABLED) != 0;
        bool pressed = (dis->itemState & ODS_SELECTED) != 0 || (tr && tr->pressed);
        bool hovered = tr && tr->hovered;

        glassui::RectF body{ static_cast<float>(S(1)), static_cast<float>(S(1)),
                             static_cast<float>(c.w - S(1)), static_cast<float>(c.h - S(3)) };
        glassui::DrawGlassButton(c, body, static_cast<float>(S(9)), uiIsLight, kind, hovered, pressed, disabled,
                                 glassui::FromRef(p.accent));

        COLORREF textCol = p.text;
        if (disabled) textCol = p.btnDisabledText;
        else if (kind == glassui::GlassButtonKind::Primary) textCol = p.accentText;
        else if (kind == glassui::GlassButtonKind::Danger) textCol = p.dangerText;

        wchar_t text[128]{};
        GetWindowTextW(dis->hwndItem, text, ARRAYSIZE(text));
        SelectObject(c.dc, fontBodyBold);
        SetBkMode(c.dc, TRANSPARENT);
        SetTextColor(c.dc, textCol);
        RECT rc{ 0, pressed ? 1 : 0, c.w, c.h - S(2) + (pressed ? 1 : 0) };
        DrawTextW(c.dc, text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        c.Present(dis->hDC, 0, 0);
    }

    // Dropdown list items (the closed combo face is painted by ComboSubclassProc).
    void DrawOwnerCombo(const DRAWITEMSTRUCT* dis)
    {
        const UiPalette& p = Pal();
        HDC hdc = dis->hDC;
        RECT rc = dis->rcItem;
        bool isSelected = (dis->itemState & ODS_SELECTED) != 0;

        COLORREF bg = isSelected ? p.comboSel : p.comboBg;
        HBRUSH brush = CreateSolidBrush(bg);
        FillRect(hdc, &rc, brush);
        DeleteObject(brush);

        if (dis->itemID != static_cast<UINT>(-1))
        {
            LRESULT len = SendMessageW(dis->hwndItem, CB_GETLBTEXTLEN, dis->itemID, 0);
            if (len >= 0 && len < 512)
            {
                std::vector<wchar_t> buf(static_cast<size_t>(len) + 1, L'\0');
                SendMessageW(dis->hwndItem, CB_GETLBTEXT, dis->itemID, reinterpret_cast<LPARAM>(buf.data()));
                RECT txtRc{ rc.left + S(8), rc.top, rc.right - S(6), rc.bottom };
                HGDIOBJ oldFont = SelectObject(hdc, fontBody);
                SetBkMode(hdc, TRANSPARENT);
                SetTextColor(hdc, p.text);
                DrawTextW(hdc, buf.data(), -1, &txtRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                SelectObject(hdc, oldFont);
            }
        }
    }

    void PaintCombo(HWND combo, HDC hdc)
    {
        const UiPalette& p = Pal();
        glassui::DibCanvas c;
        if (!SliceFor(combo, c)) return;

        POINT cur{};
        GetCursorPos(&cur);
        RECT wr{};
        GetWindowRect(combo, &wr);
        bool hovered = PtInRect(&wr, cur) != FALSE;
        bool dropped = SendMessageW(combo, CB_GETDROPPEDSTATE, 0, 0) != 0;
        bool focused = (GetFocus() == combo);

        glassui::RectF body{ static_cast<float>(S(1)), static_cast<float>(S(1)),
                             static_cast<float>(c.w - S(1)), static_cast<float>(c.h - S(2)) };
        float rad = (std::min)(static_cast<float>(S(9)), (body.y1 - body.y0) * 0.5f);
        glassui::DrawGlassInset(c, body, rad, uiIsLight);
        if (hovered || dropped || focused)
        {
            glassui::Color acc = glassui::FromRef(p.accent, dropped || focused ? 0.85f : 0.55f);
            glassui::StrokeGradient(c, body, rad, 1.0f, 0.0f, acc, glassui::Rgba(acc.r, acc.g, acc.b, acc.a * 0.7f), acc);
        }

        LRESULT sel = SendMessageW(combo, CB_GETCURSEL, 0, 0);
        if (sel != CB_ERR)
        {
            LRESULT len = SendMessageW(combo, CB_GETLBTEXTLEN, static_cast<WPARAM>(sel), 0);
            if (len >= 0 && len < 512)
            {
                std::vector<wchar_t> buf(static_cast<size_t>(len) + 1, L'\0');
                SendMessageW(combo, CB_GETLBTEXT, static_cast<WPARAM>(sel), reinterpret_cast<LPARAM>(buf.data()));
                RECT txtRc{ S(11), 0, c.w - S(28), c.h - S(1) };
                SelectObject(c.dc, fontBody);
                SetBkMode(c.dc, TRANSPARENT);
                SetTextColor(c.dc, p.text);
                DrawTextW(c.dc, buf.data(), -1, &txtRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            }
        }

        float ax = static_cast<float>(c.w - S(16));
        float ay = (body.y0 + body.y1) * 0.5f + static_cast<float>(S(1));
        float aw = static_cast<float>(S(4));
        glassui::Color ac = glassui::FromRef(p.muted, 1.0f);
        glassui::DrawAALine(c, ax - aw, ay - aw * 0.5f, ax, ay + aw * 0.5f, 1.6f, ac);
        glassui::DrawAALine(c, ax, ay + aw * 0.5f, ax + aw, ay - aw * 0.5f, 1.6f, ac);
        c.Present(hdc, 0, 0);
    }

    static LRESULT CALLBACK ComboSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam,
                                              UINT_PTR idSubclass, DWORD_PTR refData)
    {
        auto* self = reinterpret_cast<Impl*>(refData);
        switch (msg)
        {
        case WM_SETTINGCHANGE:
            if (wParam == SPI_SETDESKWALLPAPER)
            {
                self->backdrop.Invalidate();
                self->bgDirty = true;
                RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
            }
            break;

        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT:
        {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(hwnd, &ps);
            if (self) self->PaintCombo(hwnd, hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_PRINTCLIENT:
            if (self) self->PaintCombo(hwnd, reinterpret_cast<HDC>(wParam));
            return 0;
        case WM_MOUSEMOVE:
        {
            TRACKMOUSEEVENT tme{};
            tme.cbSize = sizeof(tme);
            tme.dwFlags = TME_LEAVE;
            tme.hwndTrack = hwnd;
            TrackMouseEvent(&tme);
            InvalidateRect(hwnd, nullptr, FALSE);
            break;
        }
        case WM_MOUSELEAVE:
        case WM_SETFOCUS:
        case WM_KILLFOCUS:
            InvalidateRect(hwnd, nullptr, FALSE);
            break;
        case WM_NCDESTROY:
            RemoveWindowSubclass(hwnd, ComboSubclassProc, idSubclass);
            break;
        }
        return DefSubclassProc(hwnd, msg, wParam, lParam);
    }

    LRESULT HandleSliderCustomDraw(LPNMCUSTOMDRAW nm)
    {
        if (nm->dwDrawStage == CDDS_PREPAINT)
        {
            const UiPalette& p = Pal();
            HWND h = nm->hdr.hwndFrom;
            glassui::DibCanvas c;
            if (!SliceFor(h, c)) return CDRF_DODEFAULT;

            RECT chan{};
            RECT thumb{};
            SendMessageW(h, TBM_GETCHANNELRECT, 0, reinterpret_cast<LPARAM>(&chan));
            SendMessageW(h, TBM_GETTHUMBRECT, 0, reinterpret_cast<LPARAM>(&thumb));
            float cy = static_cast<float>(c.h) * 0.5f;
            float half = static_cast<float>((std::max)(3, S(3)));
            glassui::RectF track{ static_cast<float>(chan.left), cy - half, static_cast<float>(chan.right), cy + half };
            float knobCx = static_cast<float>(thumb.left + thumb.right) * 0.5f;
            float knobR = static_cast<float>((std::max)(7, S(8)));
            bool active = (GetCapture() == h) || (GetFocus() == h);
            glassui::DrawGlassSlider(c, track, knobCx, cy, knobR, uiIsLight, active, glassui::FromRef(p.accent));
            c.Present(nm->hdc, 0, 0);
            return CDRF_SKIPDEFAULT;
        }
        return CDRF_DODEFAULT;
    }

    void OnCommand(int id, int code)
    {
        if (updatingControls) return;

        if (code == BN_CLICKED)
        {
            if (bool* chk = GetCheckboxStatePtr(id))
            {
                bool next = !(*chk);
                if (id == kChkAutostart)
                {
                    std::wstring cfgPath = cb.getConfigPath ? cb.getConfigPath() : L"";
                    std::string err;
                    if (SetAutostartEnabled(next, ExePath(), cfgPath, &err))
                    {
                        *chk = next;
                        if (cb.onAutostartChanged) cb.onAutostartChanged(next);
                        SetStatus(next ? L"已开启开机自动启动" : L"已关闭开机自动启动");
                    }
                    else
                    {
                        SetStatus(L"设置开机自启失败: " + Utf8ToWide(err), true);
                    }
                }
                else
                {
                    *chk = next;
                    if (id == kChkLightClear)
                    {
                        // Stash the value of the mode we leave, then re-range the slider for the new mode.
                        int cur = GetSliderPos(kSldLightOpacity);
                        if (next) lightUniformPct = cur; else lightClearPct = cur;
                        updatingControls = true;
                        ApplyLightSliderMode();
                        UpdateSliderLabels();
                        updatingControls = false;
                        bgDirty = true;
                        InvalidateRect(hwnd, nullptr, FALSE);
                    }
                    SetStatus(L"参数已修改，点击「应用并保存」生效");
                }
                InvalidateRect(GetDlgItem(hwnd, id), nullptr, FALSE);
                return;
            }

            switch (id)
            {
            case kBtnTogglePause:
                if (cb.setPaused && cb.isPaused)
                {
                    bool nextPaused = !cb.isPaused();
                    cb.setPaused(nextPaused);
                    UpdatePauseButtonText();
                    InvalidateRect(hwnd, nullptr, FALSE);
                    SetStatus(nextPaused ? L"已暂停毛玻璃效果并还原窗口" : L"已恢复毛玻璃效果");
                }
                break;

            case kBtnRestartAdmin:
                if (cb.restartAsAdmin) cb.restartAsAdmin();
                break;

            case kBtnApplySave:
                if (cb.applyAndSaveConfig)
                {
                    AppConfig nextCfg = ReadControlsIntoConfig();
                    std::string err;
                    if (cb.applyAndSaveConfig(nextCfg, &err))
                    {
                        loadedBaseline = nextCfg;
                        SetStatus(L"已保存 config.yaml 并应用");
                        InvalidateRect(hwnd, nullptr, FALSE);
                    }
                    else
                    {
                        SetStatus(L"保存失败: " + Utf8ToWide(err), true);
                    }
                }
                break;

            case kBtnRefreshWall:
                if (cb.refreshWallpaper)
                {
                    cb.refreshWallpaper();
                    backdrop.Invalidate();
                    bgDirty = true;
                    RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
                    SetStatus(L"已刷新壁纸模糊纹理");
                }
                break;

            case kBtnResetDefault:
            {
                AppConfig def = AppConfig::Default();
                AppConfig cur = cb.getConfig ? cb.getConfig() : def;
                def.path = cur.path;
                def.rules = cur.rules;
                def.ignoreClasses = cur.ignoreClasses;
                def.ignoreProcesses = cur.ignoreProcesses;
                ThemePolicy keepPolicy = ThemePolicy::Auto;
                if (selectedSeg == 1) keepPolicy = ThemePolicy::Light;
                else if (selectedSeg == 2) keepPolicy = ThemePolicy::Dark;
                ApplyThemeSchemePreset(def, keepPolicy);
                loadedBaseline = def;
                LoadConfigIntoControls(def);
                SetStatus(L"已加载当前方案默认参数 (点击「应用并保存」生效)");
                break;
            }

            case kBtnOpenConfig:
                if (cb.openConfigFile) cb.openConfigFile();
                break;

            case kBtnHideTray:
                ShowWindow(hwnd, SW_HIDE);
                KillTimer(hwnd, kTimerRefreshStats);
                break;

            case kBtnExitApp:
                if (cb.exitApplication) cb.exitApplication();
                break;
            }
        }
        else if (code == CBN_SELCHANGE || code == CBN_DROPDOWN || code == CBN_CLOSEUP)
        {
            InvalidateRect(GetDlgItem(hwnd, id), nullptr, FALSE);
            if (code == CBN_SELCHANGE) SetStatus(L"参数已修改，点击「应用并保存」生效");
        }
    }

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        Impl* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (msg == WM_NCCREATE)
        {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            self = reinterpret_cast<Impl*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            if (self) self->hwnd = hwnd;
            return TRUE;
        }
        if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);

        switch (msg)
        {
        case WM_CREATE:
        {
            self->dpi = WindowDpi(hwnd);
            BOOL dark = self->uiIsLight ? FALSE : TRUE;
            DwmSetWindowAttribute(hwnd, kDwmUseImmersiveDarkMode, &dark, sizeof(dark));
            DWORD corner = kDwmCornerRound;
            DwmSetWindowAttribute(hwnd, kDwmWindowCornerPreference, &corner, sizeof(corner));
            self->BuildControls();
            return 0;
        }

        case WM_SETCURSOR:
        {
            if (LOWORD(lParam) == HTCLIENT)
            {
                POINT pt{};
                GetCursorPos(&pt);
                ScreenToClient(hwnd, &pt);
                RECT pr = self->ThemePillRect();
                if (PtInRect(&pr, pt))
                {
                    SetCursor(LoadCursorW(nullptr, IDC_HAND));
                    return TRUE;
                }
            }
            break;
        }

        case WM_LBUTTONDOWN:
        {
            POINT pt{ static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)) };
            RECT pr = self->ThemePillRect();
            if (PtInRect(&pr, pt))
            {
                self->draggingPill = true;
                self->dragMoved = false;
                self->dragStartX = pt.x;
                KillTimer(hwnd, kTimerThemeAnim);
                SetCapture(hwnd);
                return 0;
            }
            break;
        }

        case WM_MOUSEMOVE:
        {
            POINT pt{ static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)) };
            RECT pr = self->ThemePillRect();
            if (self->draggingPill)
            {
                if (std::abs(pt.x - self->dragStartX) > self->S(4)) self->dragMoved = true;
                int pad = self->S(4);
                double innerL = static_cast<double>(pr.left + pad);
                double segW = static_cast<double>((pr.right - pr.left) - pad * 2) / 3.0;
                if (segW > 1.0)
                {
                    self->animSegPos = std::clamp((static_cast<double>(pt.x) - innerL - segW * 0.5) / segW, 0.0, 2.0);
                    InvalidateRect(hwnd, &pr, FALSE);
                }
                return 0;
            }
            int nextHover = PtInRect(&pr, pt) ? self->SegmentFromPoint(pt.x) : -1;
            if (nextHover != self->hoverSeg)
            {
                self->hoverSeg = nextHover;
                if (nextHover >= 0)
                {
                    TRACKMOUSEEVENT tme{};
                    tme.cbSize = sizeof(tme);
                    tme.dwFlags = TME_LEAVE;
                    tme.hwndTrack = hwnd;
                    TrackMouseEvent(&tme);
                }
                InvalidateRect(hwnd, &pr, FALSE);
            }
            break;
        }

        case WM_MOUSELEAVE:
        {
            if (self->hoverSeg != -1)
            {
                self->hoverSeg = -1;
                RECT pr = self->ThemePillRect();
                InvalidateRect(hwnd, &pr, FALSE);
            }
            break;
        }

        case WM_LBUTTONUP:
        {
            if (self->draggingPill)
            {
                POINT pt{ static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)) };
                bool moved = self->dragMoved;
                self->draggingPill = false;
                self->dragMoved = false;
                ReleaseCapture();
                int targetSeg = moved
                    ? std::clamp(static_cast<int>(std::lround(self->animSegPos)), 0, 2)
                    : self->SegmentFromPoint(pt.x);
                self->SelectThemeSegment(targetSeg);
                return 0;
            }
            break;
        }

        case WM_CAPTURECHANGED:
        {
            self->draggingPill = false;
            self->dragMoved = false;
            break;
        }

        case WM_DPICHANGED:
        {
            self->dpi = HIWORD(wParam);
            const RECT* suggested = reinterpret_cast<const RECT*>(lParam);
            if (suggested)
            {
                SetWindowPos(
                    hwnd, nullptr,
                    suggested->left, suggested->top,
                    suggested->right - suggested->left,
                    suggested->bottom - suggested->top,
                    SWP_NOZORDER | SWP_NOACTIVATE);
            }
            self->RelayoutOnDpiChange();
            return 0;
        }

        case WM_SETTINGCHANGE:
            if (wParam == SPI_SETDESKWALLPAPER)
            {
                self->backdrop.Invalidate();
                self->bgDirty = true;
                RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
            }
            break;

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT:
        {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(hwnd, &ps);
            self->HandlePaint(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_PRINTCLIENT:
        {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            if (hdc) self->HandlePaint(hdc);
            return 0;
        }

        case WM_CTLCOLORSTATIC:
        {
            const UiPalette& p = self->Pal();
            HDC hdc = reinterpret_cast<HDC>(wParam);
            HWND ctrl = reinterpret_cast<HWND>(lParam);
            int id = GetDlgCtrlID(ctrl);
            SetBkMode(hdc, TRANSPARENT);
            if (id == kLblStatus)
            {
                SetTextColor(hdc, self->statusIsError ? p.dangerText : p.statusOkText);
                SetBkColor(hdc, p.bg);
                return reinterpret_cast<LRESULT>(self->bgBrush);
            }
            if (id >= kValCornerRadius && id <= kValBrightness)
            {
                SetTextColor(hdc, p.accent);
            }
            else
            {
                SetTextColor(hdc, p.text);
            }
            SetBkColor(hdc, p.cardBg);
            return reinterpret_cast<LRESULT>(self->cardBrush);
        }

        case WM_CTLCOLORLISTBOX:
        {
            const UiPalette& p = self->Pal();
            HDC hdc = reinterpret_cast<HDC>(wParam);
            SetTextColor(hdc, p.text);
            SetBkColor(hdc, p.comboBg);
            return reinterpret_cast<LRESULT>(self->comboBrush);
        }

        case WM_MEASUREITEM:
        {
            auto* mis = reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
            if (mis && mis->CtlType == ODT_COMBOBOX)
            {
                mis->itemHeight = static_cast<UINT>(self->S(24));
                return TRUE;
            }
            break;
        }

        case WM_DRAWITEM:
        {
            const auto* dis = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
            if (!dis) break;
            if (dis->CtlType == ODT_STATIC)
            {
                self->DrawOwnerStatic(dis);
                return TRUE;
            }
            if (dis->CtlType == ODT_BUTTON)
            {
                if (self->GetCheckboxStatePtr(static_cast<int>(dis->CtlID)) != nullptr)
                {
                    self->DrawOwnerCheckbox(dis);
                }
                else
                {
                    self->DrawOwnerButton(dis);
                }
                return TRUE;
            }
            if (dis->CtlType == ODT_COMBOBOX)
            {
                self->DrawOwnerCombo(dis);
                return TRUE;
            }
            break;
        }

        case WM_NOTIFY:
        {
            auto* hdr = reinterpret_cast<NMHDR*>(lParam);
            if (hdr && hdr->code == NM_CUSTOMDRAW &&
                (hdr->idFrom == kSldCornerRadius || hdr->idFrom == kSldFocusedBg ||
                 hdr->idFrom == kSldUnfocusedBg || hdr->idFrom == kSldLightOpacity ||
                 hdr->idFrom == kSldTintOpacity || hdr->idFrom == kSldBlurRadius ||
                 hdr->idFrom == kSldSaturation || hdr->idFrom == kSldDarkBaseMix ||
                 hdr->idFrom == kSldLightBaseMix || hdr->idFrom == kSldBrightness))
            {
                return self->HandleSliderCustomDraw(reinterpret_cast<LPNMCUSTOMDRAW>(lParam));
            }
            break;
        }

        case WM_HSCROLL:
        {
            if (lParam != 0)
            {
                self->UpdateSliderLabels();
                self->SetStatus(L"参数已修改，点击「应用并保存」生效");
            }
            return 0;
        }

        case WM_COMMAND:
            self->OnCommand(LOWORD(wParam), HIWORD(wParam));
            return 0;

        case WM_TIMER:
            if (wParam == kTimerRefreshStats)
            {
                if (IsWindowVisible(hwnd))
                {
                    self->UpdatePauseButtonText();
                    RECT headerStats{ self->S(88), self->S(50), self->S(520), self->S(84) };
                    InvalidateRect(hwnd, &headerStats, FALSE);
                }
            }
            else if (wParam == kTimerClearStatus)
            {
                KillTimer(hwnd, kTimerClearStatus);
                self->statusIsError = false;
                self->statusText = L"就绪 · 修改后点击「应用并保存」";
                HWND lbl = GetDlgItem(hwnd, kLblStatus);
                if (lbl)
                {
                    SetWindowTextW(lbl, self->statusText.c_str());
                    InvalidateRect(lbl, nullptr, TRUE);
                }
            }
            else if (wParam == kTimerThemeAnim)
            {
                double target = static_cast<double>(self->selectedSeg);
                double diff = target - self->animSegPos;
                if (std::abs(diff) <= 0.03)
                {
                    self->animSegPos = target;
                    KillTimer(hwnd, kTimerThemeAnim);
                }
                else
                {
                    self->animSegPos += diff * 0.35;
                }
                RECT pr = self->ThemePillRect();
                InvalidateRect(hwnd, &pr, FALSE);
            }
            return 0;

        case WM_CLOSE:
            ShowWindow(hwnd, SW_HIDE);
            KillTimer(hwnd, kTimerRefreshStats);
            return 0;

        case WM_DESTROY:
            KillTimer(hwnd, kTimerRefreshStats);
            KillTimer(hwnd, kTimerClearStatus);
            KillTimer(hwnd, kTimerThemeAnim);
            self->hwnd = nullptr;
            return 0;
        }

        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
};

SettingsWindow::SettingsWindow(SettingsUiCallbacks callbacks)
    : impl_(new Impl(std::move(callbacks)))
{
}

SettingsWindow::~SettingsWindow()
{
    if (hwnd_ && IsWindow(hwnd_))
    {
        DestroyWindow(hwnd_);
    }
    hwnd_ = nullptr;
    delete impl_;
    impl_ = nullptr;
}

bool SettingsWindow::Create(HINSTANCE hInst)
{
    if (hwnd_ && IsWindow(hwnd_)) return true;

    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES | ICC_BAR_CLASSES;
    InitCommonControlsEx(&icc);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = Impl::WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = impl_->bgBrush;
    wc.lpszClassName = kSettingsClassName;
    wc.hIcon = static_cast<HICON>(LoadImageW(
        hInst, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR));
    wc.hIconSm = static_cast<HICON>(LoadImageW(
        hInst, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR));
    RegisterClassExW(&wc);

    impl_->hInst = hInst;

    POINT cursor{};
    GetCursorPos(&cursor);
    HMONITOR mon = MonitorFromPoint(cursor, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(mon, &mi);

    // Estimate DPI from work area before creation, then refine after CreateWindowExW.
    HDC screenDc = GetDC(nullptr);
    UINT approxDpi = screenDc ? static_cast<UINT>(GetDeviceCaps(screenDc, LOGPIXELSX)) : 96;
    if (screenDc) ReleaseDC(nullptr, screenDc);
    if (approxDpi == 0) approxDpi = 96;

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    RECT rc{ 0, 0, ScaleDip(kClientWidthDip, approxDpi), ScaleDip(kClientHeightDip, approxDpi) };
    AdjustWindowRectExForDpi(&rc, style, FALSE, 0, approxDpi);

    int winW = rc.right - rc.left;
    int winH = rc.bottom - rc.top;
    int x = mi.rcWork.left + ((mi.rcWork.right - mi.rcWork.left) - winW) / 2;
    int y = mi.rcWork.top + ((mi.rcWork.bottom - mi.rcWork.top) - winH) / 2;

    hwnd_ = CreateWindowExW(
        0,
        kSettingsClassName,
        L"TranslucentWindowsNew 控制中心",
        style,
        x, y, winW, winH,
        nullptr, nullptr, hInst, impl_);
    if (!hwnd_) return false;

    UINT actualDpi = WindowDpi(hwnd_);
    if (actualDpi != approxDpi)
    {
        RECT rc2{ 0, 0, ScaleDip(kClientWidthDip, actualDpi), ScaleDip(kClientHeightDip, actualDpi) };
        AdjustWindowRectExForDpi(&rc2, style, FALSE, 0, actualDpi);
        int w2 = rc2.right - rc2.left;
        int h2 = rc2.bottom - rc2.top;
        int x2 = mi.rcWork.left + ((mi.rcWork.right - mi.rcWork.left) - w2) / 2;
        int y2 = mi.rcWork.top + ((mi.rcWork.bottom - mi.rcWork.top) - h2) / 2;
        SetWindowPos(hwnd_, nullptr, x2, y2, w2, h2, SWP_NOZORDER | SWP_NOACTIVATE);
    }

    SyncFromApp();
    return true;
}

void SettingsWindow::ShowAndFocus()
{
    if (!hwnd_ || !IsWindow(hwnd_)) return;
    SyncFromApp();
    if (IsIconic(hwnd_)) ShowWindow(hwnd_, SW_RESTORE);
    ShowWindow(hwnd_, SW_SHOW);
    SetForegroundWindow(hwnd_);
    SetTimer(hwnd_, kTimerRefreshStats, 1000, nullptr);
}

void SettingsWindow::Hide()
{
    if (!hwnd_ || !IsWindow(hwnd_)) return;
    ShowWindow(hwnd_, SW_HIDE);
    KillTimer(hwnd_, kTimerRefreshStats);
}

void SettingsWindow::SyncFromApp()
{
    if (!hwnd_ || !IsWindow(hwnd_)) return;
    AppConfig cfg = impl_->cb.getConfig ? impl_->cb.getConfig() : AppConfig::Default();
    impl_->loadedBaseline = cfg;
    impl_->LoadConfigIntoControls(cfg);
    impl_->UpdatePauseButtonText();
}

void SettingsWindow::RefreshStats()
{
    if (!hwnd_ || !IsWindow(hwnd_) || !IsWindowVisible(hwnd_)) return;
    impl_->UpdatePauseButtonText();
    RECT headerStats{ impl_->S(88), impl_->S(50), impl_->S(520), impl_->S(84) };
    InvalidateRect(hwnd_, &headerStats, FALSE);
}

bool CaptureSettingsUiPng(HWND hwnd, const std::wstring& outPath)
{
    if (!hwnd || !IsWindow(hwnd) || outPath.empty()) return false;

    RECT rc{};
    if (!GetWindowRect(hwnd, &rc)) return false;
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return false;

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h; // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HDC screenDc = GetDC(nullptr);
    HDC memDc = CreateCompatibleDC(screenDc);
    HBITMAP dib = CreateDIBSection(memDc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (screenDc) ReleaseDC(nullptr, screenDc);

    if (!memDc || !dib || !bits)
    {
        if (dib) DeleteObject(dib);
        if (memDc) DeleteDC(memDc);
        return false;
    }

    HGDIOBJ oldBmp = SelectObject(memDc, dib);
    RECT fillRc{ 0, 0, w, h };
    HBRUSH bgBrush = reinterpret_cast<HBRUSH>(GetClassLongPtrW(hwnd, GCLP_HBRBACKGROUND));
    if (bgBrush)
    {
        FillRect(memDc, &fillRc, bgBrush);
    }
    else
    {
        HBRUSH fallback = CreateSolidBrush(kDarkPalette.bg);
        FillRect(memDc, &fillRc, fallback);
        DeleteObject(fallback);
    }

    BOOL ok = PrintWindow(hwnd, memDc, PW_RENDERFULLCONTENT);
    if (!ok) ok = PrintWindow(hwnd, memDc, 0);

    // Ensure opaque alpha channel in 32-bit DIB buffer after GDI PrintWindow.
    uint32_t* px = static_cast<uint32_t*>(bits);
    const size_t totalPx = static_cast<size_t>(w) * static_cast<size_t>(h);
    for (size_t i = 0; i < totalPx; ++i)
    {
        px[i] |= 0xFF000000u;
    }

    EnsureDir(DirName(outPath));

    bool saved = false;
    if (ok)
    {
        using Microsoft::WRL::ComPtr;
        ComPtr<IWICImagingFactory> factory;
        HRESULT hr = CoCreateInstance(
            CLSID_WICImagingFactory,
            nullptr,
            CLSCTX_INPROC_SERVER,
            IID_PPV_ARGS(&factory));
        if (SUCCEEDED(hr))
        {
            ComPtr<IWICStream> stream;
            hr = factory->CreateStream(&stream);
            if (SUCCEEDED(hr))
            {
                hr = stream->InitializeFromFilename(outPath.c_str(), GENERIC_WRITE);
            }
            ComPtr<IWICBitmapEncoder> encoder;
            if (SUCCEEDED(hr))
            {
                hr = factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder);
            }
            if (SUCCEEDED(hr))
            {
                hr = encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache);
            }
            ComPtr<IWICBitmapFrameEncode> frame;
            if (SUCCEEDED(hr))
            {
                hr = encoder->CreateNewFrame(&frame, nullptr);
            }
            if (SUCCEEDED(hr))
            {
                hr = frame->Initialize(nullptr);
            }
            if (SUCCEEDED(hr))
            {
                hr = frame->SetSize(static_cast<UINT>(w), static_cast<UINT>(h));
            }
            WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
            if (SUCCEEDED(hr))
            {
                hr = frame->SetPixelFormat(&fmt);
            }
            ComPtr<IWICBitmap> wicBmp;
            if (SUCCEEDED(hr))
            {
                hr = factory->CreateBitmapFromMemory(
                    static_cast<UINT>(w),
                    static_cast<UINT>(h),
                    GUID_WICPixelFormat32bppBGR,
                    static_cast<UINT>(w * 4),
                    static_cast<UINT>(totalPx * 4),
                    static_cast<BYTE*>(bits),
                    &wicBmp);
            }
            if (SUCCEEDED(hr))
            {
                hr = frame->WriteSource(wicBmp.Get(), nullptr);
            }
            if (SUCCEEDED(hr))
            {
                hr = frame->Commit();
            }
            if (SUCCEEDED(hr))
            {
                hr = encoder->Commit();
            }
            saved = SUCCEEDED(hr);
        }
    }

    SelectObject(memDc, oldBmp);
    DeleteObject(dib);
    DeleteDC(memDc);
    return saved;
}
} // namespace tw
