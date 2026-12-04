#pragma once
#include "config.h"
#include "dwm_private.h"
#include "wallpaper_engine.h"

#include <d2d1_1.h>
#include <d3d11.h>
#include <dcomp.h>
#include <dwmapi.h>
#include <wrl/client.h>

#include <cstdint>
#include <memory>

namespace tw
{
enum class WindowTheme
{
    Dark = 0,
    Light = 1,
};

struct PaneVisualTree
{
    HWND paneHwnd = nullptr;
    HWND targetHwnd = nullptr;
    bool isBehind = false;
    bool isLight = false;
    bool thumbnailAttached = false;
    HRESULT lastThumbUpdateHr = S_OK;
    RECT lastThumbDest{};
    RECT lastThumbSrc{};

    Microsoft::WRL::ComPtr<IDCompositionTarget> target;
    Microsoft::WRL::ComPtr<IDCompositionVisual3> rootVisual;
    Microsoft::WRL::ComPtr<IDCompositionRectangleClip> rootClip;

    Microsoft::WRL::ComPtr<IDCompositionVisual3> wallpaperVisual;
    Microsoft::WRL::ComPtr<IDCompositionScaleTransform> wallpaperScale;

    Microsoft::WRL::ComPtr<IDCompositionVisual3> tintVisual;
    Microsoft::WRL::ComPtr<IDCompositionSurface> tintSurface;
    Microsoft::WRL::ComPtr<IDCompositionScaleTransform> tintScale;

    // Foreground keying chain (only when !isBehind)
    Microsoft::WRL::ComPtr<IDCompositionVisual3> thumbContainerVisual;
    Microsoft::WRL::ComPtr<IDCompositionVisual> thumbVisual;
    HTHUMBNAIL thumbHandle = nullptr;
    Microsoft::WRL::ComPtr<IDCompositionColorMatrixEffect> colorMatrix;
    Microsoft::WRL::ComPtr<IDCompositionTableTransferEffect> tableTransfer;
    Microsoft::WRL::ComPtr<IDCompositionCompositeEffect> compositeEffect;

    // Foreground blend state: light = uniform visual opacity, dark = luminance keying effect
    bool effectAttached = false;
    float cachedUniformOpacity = -1.0f;

    ColorRgb cachedTintColor{};
    bool cachedTintIsLight = false;
    bool cachedLutIsLight = false;
    double cachedTintOpacity = -1.0;
    int cachedSheenAlpha = -1;
    double cachedBgOpacity = -1.0;
    double cachedTextOpacity = -1.0;
    double cachedLow = -1.0;
    double cachedHigh = -1.0;
};

class GlassCompositor
{
public:
    GlassCompositor() = default;
    ~GlassCompositor();

    bool Initialize(const AppConfig& cfg);
    void Shutdown();
    void UpdateConfig(const AppConfig& cfg, bool hasLightPanes);
    void RefreshStaticWallpaper(bool hasLightPanes);
    bool TickWallpaper(bool hasLightPanes);

    std::unique_ptr<PaneVisualTree> CreatePane(
        HWND targetHwnd,
        bool isBehind,
        bool isLight,
        bool focused,
        const GlassStyle& style,
        const KeyingConfig& keying,
        float cornerRadiusDip);

    void DestroyPane(std::unique_ptr<PaneVisualTree>& pane);

    bool UpdatePaneGeometry(
        PaneVisualTree& pane,
        const RECT& rawRect,
        const RECT& visRect,
        UINT dpi,
        bool isMaximized,
        float cornerRadiusDip);

    void UpdatePaneStyle(
        PaneVisualTree& pane,
        bool focused,
        const GlassStyle& style,
        const KeyingConfig& keying);

    void UpdatePaneTheme(
        PaneVisualTree& pane,
        bool isLight,
        bool focused,
        const GlassStyle& style,
        const KeyingConfig& keying);

    static void BuildKeyingLut(
        bool isLight,
        double bgOpacity,
        double textOpacity,
        double low,
        double high,
        float outLut[64]);

    bool Commit();

    WindowTheme DetectWindowTheme(HWND hwnd, double lightMedianThreshold);

    bool DwmSharedSupported() const { return dwmPrivate_.Ready(); }
    bool IsLiveWallpaperActive() const { return wallpaper_.IsLiveActive(); }
    bool TestCaptureWallpaperWindow(HWND hwnd, bool& outRenderedNewFrame)
    {
        return wallpaper_.CaptureFromWindow(hwnd, outRenderedNewFrame, false);
    }

private:
    AppConfig cfg_;
    DwmPrivateApi dwmPrivate_;

    Microsoft::WRL::ComPtr<ID3D11Device> d3dDevice_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> d3dContext_;
    Microsoft::WRL::ComPtr<ID2D1Factory1> d2dFactory_;
    Microsoft::WRL::ComPtr<ID2D1Device> d2dDevice_;
    Microsoft::WRL::ComPtr<IDCompositionDevice3> dcompDevice_;
    Microsoft::WRL::ComPtr<IDCompositionDesktopDevice> dcompDesktop_;

    WallpaperEngine wallpaper_;
    bool paneClassRegistered_ = false;
    bool initialized_ = false;

    bool CreatePaneHwnd(PaneVisualTree& pane);
    void ComputeThumbnailRects(HWND targetHwnd, const RECT& rawRect, const RECT& visRect, RECT& outDest, RECT& outSrc);
    bool AttachSharedThumbnail(PaneVisualTree& pane, const RECT& rcDest, const RECT& rcSrc);
    void DetachSharedThumbnail(PaneVisualTree& pane);
    void RedrawTintSurface(PaneVisualTree& pane, ColorRgb color, double tintOpacity, int sheenAlpha);
    // Light "clear" panes tint with the bright frosted color; otherwise the style's glass color.
    ColorRgb TintColorFor(bool isLight, const GlassStyle& style) const
    {
        if (isLight && cfg_.keying.lightClear) return cfg_.wallpaper.lightClearColor;
        return isLight ? style.lightGlassColor : style.glassColor;
    }
    void UpdateKeyingLut(PaneVisualTree& pane, bool isLight, double bgOpacity, double textOpacity, double low, double high);
    void ApplyForegroundBlend(PaneVisualTree& pane, bool isLight, const GlassStyle& style, const KeyingConfig& keying);
};
} // namespace tw
