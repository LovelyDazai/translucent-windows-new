#include "glass_compositor.h"
#include "common.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace tw
{
using Microsoft::WRL::ComPtr;

namespace
{
constexpr const wchar_t* kPaneClassName = L"TWNew_GlassPane";
constexpr DWORD kDwmTnpEnable3d = 0x04000000u;

LRESULT CALLBACK PaneWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_NCHITTEST:
        return HTTRANSPARENT;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_ERASEBKGND:
        return 1;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

WallpaperConfig WallpaperCfgFor(const AppConfig& cfg)
{
    WallpaperConfig wc = cfg.wallpaper;
    wc.lightClearActive = cfg.keying.lightClear;
    return wc;
}
} // namespace

GlassCompositor::~GlassCompositor()
{
    Shutdown();
}

bool GlassCompositor::Initialize(const AppConfig& cfg)
{
    cfg_ = cfg;
    dwmPrivate_.Load();

    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    D3D_FEATURE_LEVEL flOut = D3D_FEATURE_LEVEL_11_0;
    static const D3D_FEATURE_LEVEL levels[] = {
        D3D_FEATURE_LEVEL_11_1,
        D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_1,
        D3D_FEATURE_LEVEL_10_0
    };

    HRESULT hr = D3D11CreateDevice(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
        levels, ARRAYSIZE(levels), D3D11_SDK_VERSION,
        &d3dDevice_, &flOut, &d3dContext_);
    if (FAILED(hr))
    {
        hr = D3D11CreateDevice(
            nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags,
            levels, ARRAYSIZE(levels), D3D11_SDK_VERSION,
            &d3dDevice_, &flOut, &d3dContext_);
        if (FAILED(hr))
        {
            Logger::Get().Warn("D3D11CreateDevice failed hr=" + std::to_string(static_cast<long>(hr)));
            return false;
        }
    }

    ComPtr<IDXGIDevice> dxgiDevice;
    hr = d3dDevice_.As(&dxgiDevice);
    if (FAILED(hr))
    {
        Logger::Get().Warn("d3dDevice_.As(IDXGIDevice) failed hr=" + std::to_string(static_cast<long>(hr)));
        return false;
    }

    hr = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, IID_PPV_ARGS(&d2dFactory_));
    if (FAILED(hr))
    {
        Logger::Get().Warn("D2D1CreateFactory failed hr=" + std::to_string(static_cast<long>(hr)));
        return false;
    }
    hr = d2dFactory_->CreateDevice(dxgiDevice.Get(), &d2dDevice_);
    if (FAILED(hr))
    {
        Logger::Get().Warn("d2dFactory_->CreateDevice failed hr=" + std::to_string(static_cast<long>(hr)));
        return false;
    }

    hr = DCompositionCreateDevice3(d2dDevice_.Get(), IID_PPV_ARGS(&dcompDesktop_));
    if (FAILED(hr))
    {
        hr = DCompositionCreateDevice2(d2dDevice_.Get(), IID_PPV_ARGS(&dcompDesktop_));
    }
    if (FAILED(hr))
    {
        hr = DCompositionCreateDevice3(nullptr, IID_PPV_ARGS(&dcompDesktop_));
    }
    if (FAILED(hr) || !dcompDesktop_)
    {
        Logger::Get().Warn("DCompositionCreateDevice failed hr=" + std::to_string(static_cast<long>(hr)));
        return false;
    }
    hr = dcompDesktop_.As(&dcompDevice_);
    if (FAILED(hr) || !dcompDevice_)
    {
        Logger::Get().Warn("QI IDCompositionDevice3 failed hr=" + std::to_string(static_cast<long>(hr)));
        return false;
    }

    if (!wallpaper_.Initialize(d3dDevice_.Get(), d2dDevice_.Get(), dcompDevice_.Get(), WallpaperCfgFor(cfg_)))
    {
        Logger::Get().Warn("WallpaperEngine::Initialize failed.");
        return false;
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = PaneWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = kPaneClassName;
    if (RegisterClassExW(&wc) || GetLastError() == ERROR_CLASS_ALREADY_EXISTS)
    {
        paneClassRegistered_ = true;
    }

    initialized_ = true;
    return true;
}

void GlassCompositor::Shutdown()
{
    initialized_ = false;
    wallpaper_.Shutdown();
    dcompDesktop_.Reset();
    dcompDevice_.Reset();
    d2dDevice_.Reset();
    d2dFactory_.Reset();
    d3dContext_.Reset();
    d3dDevice_.Reset();
}

void GlassCompositor::UpdateConfig(const AppConfig& cfg, bool hasLightPanes)
{
    cfg_ = cfg;
    wallpaper_.UpdateConfig(WallpaperCfgFor(cfg), hasLightPanes);
}

void GlassCompositor::RefreshStaticWallpaper(bool hasLightPanes)
{
    wallpaper_.RefreshStatic(hasLightPanes);
    Commit();
}

bool GlassCompositor::TickWallpaper(bool hasLightPanes)
{
    if (!initialized_) return false;
    if (wallpaper_.TickLive(hasLightPanes))
    {
        return Commit();
    }
    return false;
}

bool GlassCompositor::CreatePaneHwnd(PaneVisualTree& pane)
{
    DWORD exStyle = WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW;
    pane.paneHwnd = CreateWindowExW(
        exStyle,
        kPaneClassName,
        L"TWNew_Pane",
        WS_POPUP,
        -32000, -32000, 100, 100,
        nullptr,
        nullptr,
        GetModuleHandleW(nullptr),
        nullptr);
    if (!pane.paneHwnd) return false;

    // Proven cross-process click-through guarantee
    SetLayeredWindowAttributes(pane.paneHwnd, 0, 255, LWA_ALPHA);
    return true;
}

void GlassCompositor::ComputeThumbnailRects(
    HWND targetHwnd,
    const RECT& rawRect,
    const RECT& visRect,
    RECT& outDest,
    RECT& outSrc)
{
    LONG visW = (std::max)(1L, visRect.right - visRect.left);
    LONG visH = (std::max)(1L, visRect.bottom - visRect.top);
    outDest = { 0, 0, visW, visH };

    SIZE srcSize{ (std::max)(1L, rawRect.right - rawRect.left), (std::max)(1L, rawRect.bottom - rawRect.top) };
    if (dwmPrivate_.queryThumbnailSourceSize)
    {
        SIZE queried{};
        if (SUCCEEDED(dwmPrivate_.queryThumbnailSourceSize(targetHwnd, FALSE, &queried)) &&
            queried.cx > 0 && queried.cy > 0)
        {
            srcSize = queried;
        }
    }

    LONG cropL = (std::max)(0L, visRect.left - rawRect.left);
    LONG cropT = (std::max)(0L, visRect.top - rawRect.top);
    if (cropL >= srcSize.cx) cropL = 0;
    if (cropT >= srcSize.cy) cropT = 0;
    LONG cropR = (std::min)(srcSize.cx, cropL + visW);
    LONG cropB = (std::min)(srcSize.cy, cropT + visH);
    if (cropR <= cropL) cropR = (std::min)(srcSize.cx, cropL + 1L);
    if (cropB <= cropT) cropB = (std::min)(srcSize.cy, cropT + 1L);
    outSrc = { cropL, cropT, cropR, cropB };
}

bool GlassCompositor::AttachSharedThumbnail(PaneVisualTree& pane, const RECT& rcDest, const RECT& rcSrc)
{
    if (!dwmPrivate_.Ready() || !pane.paneHwnd || !pane.targetHwnd) return false;
    if (rcDest.right <= rcDest.left || rcDest.bottom <= rcDest.top ||
        rcSrc.right <= rcSrc.left || rcSrc.bottom <= rcSrc.top)
    {
        return false;
    }

    DWM_THUMBNAIL_PROPERTIES props{};
    props.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_RECTSOURCE | DWM_TNP_VISIBLE |
                    DWM_TNP_OPACITY | DWM_TNP_SOURCECLIENTAREAONLY | kDwmTnpEnable3d;
    props.fVisible = TRUE;
    props.opacity = 255;
    props.fSourceClientAreaOnly = FALSE;
    props.rcDestination = rcDest;
    props.rcSource = rcSrc;

    void* rawVisual = nullptr;
    HTHUMBNAIL newHandle = nullptr;
    HRESULT hr = dwmPrivate_.createSharedThumbnailVisual(
        pane.paneHwnd,
        pane.targetHwnd,
        2,
        &props,
        dcompDevice_.Get(),
        &rawVisual,
        &newHandle);
    if (hr == E_INVALIDARG)
    {
        props.dwFlags &= ~kDwmTnpEnable3d;
        rawVisual = nullptr;
        newHandle = nullptr;
        hr = dwmPrivate_.createSharedThumbnailVisual(
            pane.paneHwnd,
            pane.targetHwnd,
            2,
            &props,
            dcompDevice_.Get(),
            &rawVisual,
            &newHandle);
    }
    pane.lastThumbUpdateHr = hr;
    if (FAILED(hr) || !rawVisual || !newHandle)
    {
        Logger::Get().Warn("DwmpCreateSharedThumbnailVisual failed hr=" + std::to_string(static_cast<long>(hr)));
        return false;
    }

    ComPtr<IDCompositionVisual> newVisual;
    newVisual.Attach(static_cast<IDCompositionVisual*>(rawVisual));

    // Atomic swap: replace visual first, then unregister old handle.
    pane.thumbContainerVisual->RemoveAllVisuals();
    pane.thumbContainerVisual->AddVisual(newVisual.Get(), FALSE, nullptr);
    if (pane.thumbHandle)
    {
        DwmUnregisterThumbnail(pane.thumbHandle);
    }
    pane.thumbVisual = std::move(newVisual);
    pane.thumbHandle = newHandle;
    pane.lastThumbDest = rcDest;
    pane.lastThumbSrc = rcSrc;
    pane.thumbnailAttached = true;
    return true;
}

void GlassCompositor::DetachSharedThumbnail(PaneVisualTree& pane)
{
    if (pane.thumbContainerVisual) pane.thumbContainerVisual->RemoveAllVisuals();
    pane.thumbVisual.Reset();
    if (pane.thumbHandle)
    {
        DwmUnregisterThumbnail(pane.thumbHandle);
        pane.thumbHandle = nullptr;
    }
    pane.thumbnailAttached = false;
}

void GlassCompositor::RedrawTintSurface(PaneVisualTree& pane, ColorRgb color, double tintOpacity, int sheenAlpha)
{
    if (!pane.tintVisual) return;
    float effTint = static_cast<float>(tintOpacity);
    pane.tintVisual->SetOpacity(std::clamp(effTint, 0.0f, 1.0f));

    if (pane.cachedTintColor == color && pane.cachedSheenAlpha == sheenAlpha &&
        pane.cachedTintIsLight == pane.isLight && pane.cachedTintOpacity >= 0.0)
    {
        pane.cachedTintOpacity = tintOpacity;
        return;
    }
    if (!pane.tintSurface) return;

    ComPtr<ID2D1DeviceContext> dc;
    POINT offset{};
    HRESULT hr = pane.tintSurface->BeginDraw(nullptr, IID_PPV_ARGS(&dc), &offset);
    if (FAILED(hr) || !dc) return;

    float sheenMix = std::clamp(static_cast<float>(sheenAlpha) / 255.0f, 0.0f, 1.0f);
    float r = color.r / 255.0f;
    float g = color.g / 255.0f;
    float b = color.b / 255.0f;

    dc->SetTransform(D2D1::Matrix3x2F::Translation(static_cast<float>(offset.x), static_cast<float>(offset.y)));
    dc->PushAxisAlignedClip(D2D1::RectF(0.0f, 0.0f, 1.0f, 64.0f), D2D1_ANTIALIAS_MODE_ALIASED);
    dc->Clear(D2D1::ColorF(r, g, b, 1.0f));
    if (sheenMix > 0.0f)
    {
        const float sr = r + (235.0f / 255.0f - r) * sheenMix;
        const float sg = g + (242.0f / 255.0f - g) * sheenMix;
        const float sb = b + (255.0f / 255.0f - b) * sheenMix;
        D2D1_GRADIENT_STOP stops[2]{};
        stops[0].position = 0.0f;
        stops[0].color = D2D1::ColorF(sr, sg, sb, 1.0f);
        stops[1].position = 1.0f;
        stops[1].color = D2D1::ColorF(r, g, b, 1.0f);
        ComPtr<ID2D1GradientStopCollection> coll;
        ComPtr<ID2D1LinearGradientBrush> brush;
        if (SUCCEEDED(dc->CreateGradientStopCollection(stops, 2, &coll)) &&
            SUCCEEDED(dc->CreateLinearGradientBrush(
                D2D1::LinearGradientBrushProperties(D2D1::Point2F(0.0f, 0.0f), D2D1::Point2F(0.0f, 38.0f)),
                coll.Get(),
                &brush)))
        {
            dc->FillRectangle(D2D1::RectF(0.0f, 0.0f, 1.0f, 38.0f), brush.Get());
        }
    }
    dc->PopAxisAlignedClip();
    dc->SetTransform(D2D1::Matrix3x2F::Identity());

    pane.tintSurface->EndDraw();
    pane.cachedTintColor = color;
    pane.cachedTintIsLight = pane.isLight;
    pane.cachedTintOpacity = tintOpacity;
    pane.cachedSheenAlpha = sheenAlpha;
}

void GlassCompositor::BuildKeyingLut(
    bool isLight,
    double bgOpacity,
    double textOpacity,
    double low,
    double high,
    float outLut[64])
{
    constexpr UINT kN = 64;
    double span = (std::max)(0.02, high - low);
    for (UINT i = 0; i < kN; ++i)
    {
        double luma = static_cast<double>(i) / static_cast<double>(kN - 1);
        double t = std::clamp((luma - low) / span, 0.0, 1.0);
        double smooth = t * t * (3.0 - 2.0 * t);
        // Dark mode: low luma = dark bg (bgOpacity) -> high luma = bright text (textOpacity)
        // Light mode: low luma = dark text/icons (textOpacity) -> high luma = bright white bg (bgOpacity)
        double alpha = isLight
            ? (textOpacity + (bgOpacity - textOpacity) * smooth)
            : (bgOpacity + (textOpacity - bgOpacity) * smooth);
        outLut[i] = static_cast<float>(std::clamp(alpha, 0.0, 1.0));
    }
}

void GlassCompositor::UpdateKeyingLut(
    PaneVisualTree& pane,
    bool isLight,
    double bgOpacity,
    double textOpacity,
    double low,
    double high)
{
    if (!pane.tableTransfer) return;
    if (pane.cachedBgOpacity >= 0.0 &&
        pane.cachedLutIsLight == isLight &&
        std::abs(pane.cachedBgOpacity - bgOpacity) < 0.002 &&
        std::abs(pane.cachedTextOpacity - textOpacity) < 0.002 &&
        std::abs(pane.cachedLow - low) < 0.002 &&
        std::abs(pane.cachedHigh - high) < 0.002)
    {
        return;
    }

    float lut[64]{};
    BuildKeyingLut(isLight, bgOpacity, textOpacity, low, high, lut);

    pane.tableTransfer->SetAlphaTable(lut, 64);
    pane.cachedLutIsLight = isLight;
    pane.cachedBgOpacity = bgOpacity;
    pane.cachedTextOpacity = textOpacity;
    pane.cachedLow = low;
    pane.cachedHigh = high;
}

void GlassCompositor::ApplyForegroundBlend(
    PaneVisualTree& pane,
    bool isLight,
    const GlassStyle& style,
    const KeyingConfig& keying)
{
    if (!pane.thumbContainerVisual) return;
    if (isLight && !keying.lightClear)
    {
        // Legacy light windows: uniform opacity blend over the frosted wallpaper (no luminance keying).
        if (pane.effectAttached)
        {
            pane.thumbContainerVisual->SetEffect(nullptr);
            pane.effectAttached = false;
        }
        float op = std::clamp(static_cast<float>(style.lightBgOpacity), 0.20f, 0.96f);
        if (std::abs(pane.cachedUniformOpacity - op) > 0.001f)
        {
            pane.thumbContainerVisual->SetOpacity(op);
            pane.cachedUniformOpacity = op;
        }
    }
    else
    {
        if (std::abs(pane.cachedUniformOpacity - 1.0f) > 0.001f)
        {
            pane.thumbContainerVisual->SetOpacity(1.0f);
            pane.cachedUniformOpacity = 1.0f;
        }
        if (isLight)
        {
            // Light "clear" glass: near-white background -> lightClearBgOpacity (see-through),
            // dark text / icons / colored content -> textOpacity (kept solid). Mirror of dark keying.
            UpdateKeyingLut(pane, true, style.lightClearBgOpacity, style.textOpacity, keying.lightLow, keying.lightHigh);
        }
        else
        {
            UpdateKeyingLut(pane, false, style.bgOpacity, style.textOpacity, keying.darkLow, keying.darkHigh);
        }
        if (!pane.effectAttached && pane.compositeEffect)
        {
            pane.thumbContainerVisual->SetEffect(pane.compositeEffect.Get());
            pane.effectAttached = true;
        }
    }
}

std::unique_ptr<PaneVisualTree> GlassCompositor::CreatePane(
    HWND targetHwnd,
    bool isBehind,
    bool isLight,
    bool focused,
    const GlassStyle& style,
    const KeyingConfig& keying,
    float cornerRadiusDip)
{
    if (!initialized_ || !dcompDevice_) return nullptr;
    (void)focused;
    if (!isBehind && !dwmPrivate_.Ready()) return nullptr;

    if (isLight) wallpaper_.EnsureLightSurfaceReady();

    auto pane = std::make_unique<PaneVisualTree>();
    pane->targetHwnd = targetHwnd;
    pane->isBehind = isBehind;
    pane->isLight = isLight;

    if (!CreatePaneHwnd(*pane)) return nullptr;

    if (FAILED(dcompDesktop_->CreateTargetForHwnd(pane->paneHwnd, TRUE, &pane->target)))
    {
        DestroyPane(pane);
        return nullptr;
    }

    ComPtr<IDCompositionVisual2> root2, wall2, tint2, thumbC2;
    if (FAILED(dcompDevice_->CreateVisual(&root2)) || FAILED(root2.As(&pane->rootVisual)))
    {
        DestroyPane(pane);
        return nullptr;
    }
    if (FAILED(dcompDevice_->CreateRectangleClip(&pane->rootClip)))
    {
        DestroyPane(pane);
        return nullptr;
    }
    pane->rootClip->SetLeft(0.0f);
    pane->rootClip->SetTop(0.0f);
    pane->rootClip->SetRight(100.0f);
    pane->rootClip->SetBottom(100.0f);
    pane->rootClip->SetTopLeftRadiusX(cornerRadiusDip);
    pane->rootClip->SetTopLeftRadiusY(cornerRadiusDip);
    pane->rootClip->SetTopRightRadiusX(cornerRadiusDip);
    pane->rootClip->SetTopRightRadiusY(cornerRadiusDip);
    pane->rootClip->SetBottomLeftRadiusX(cornerRadiusDip);
    pane->rootClip->SetBottomLeftRadiusY(cornerRadiusDip);
    pane->rootClip->SetBottomRightRadiusX(cornerRadiusDip);
    pane->rootClip->SetBottomRightRadiusY(cornerRadiusDip);
    pane->rootVisual->SetClip(pane->rootClip.Get());

    // Wallpaper visual sharing desktop surface (ZERO per-window swapchain)
    if (FAILED(dcompDevice_->CreateVisual(&wall2)) || FAILED(wall2.As(&pane->wallpaperVisual)) ||
        FAILED(dcompDevice_->CreateScaleTransform(&pane->wallpaperScale)))
    {
        DestroyPane(pane);
        return nullptr;
    }
    pane->wallpaperScale->SetScaleX(wallpaper_.ScaleFactor());
    pane->wallpaperScale->SetScaleY(wallpaper_.ScaleFactor());
    pane->wallpaperVisual->SetContent(isLight ? wallpaper_.LightSurface() : wallpaper_.DarkSurface());
    pane->wallpaperVisual->SetTransform(pane->wallpaperScale.Get());
    pane->rootVisual->AddVisual(pane->wallpaperVisual.Get(), FALSE, nullptr);

    // 1x64 Tint + top sheen visual
    if (FAILED(dcompDevice_->CreateVisual(&tint2)) || FAILED(tint2.As(&pane->tintVisual)) ||
        FAILED(dcompDevice_->CreateScaleTransform(&pane->tintScale)) ||
        FAILED(dcompDevice_->CreateSurface(1, 64, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &pane->tintSurface)))
    {
        DestroyPane(pane);
        return nullptr;
    }
    pane->tintVisual->SetContent(pane->tintSurface.Get());
    pane->tintVisual->SetTransform(pane->tintScale.Get());
    pane->rootVisual->AddVisual(pane->tintVisual.Get(), TRUE, pane->wallpaperVisual.Get());
    RedrawTintSurface(*pane, TintColorFor(isLight, style), style.tintOpacity, style.sheenAlpha);

    // Layer 3 foreground keying visual (only in dwm_shared mode)
    if (!isBehind)
    {
        if (FAILED(dcompDevice_->CreateVisual(&thumbC2)) || FAILED(thumbC2.As(&pane->thumbContainerVisual)))
        {
            DestroyPane(pane);
            return nullptr;
        }
        if (FAILED(dcompDevice_->CreateColorMatrixEffect(&pane->colorMatrix)) ||
            FAILED(dcompDevice_->CreateTableTransferEffect(&pane->tableTransfer)) ||
            FAILED(dcompDevice_->CreateCompositeEffect(&pane->compositeEffect)))
        {
            DestroyPane(pane);
            return nullptr;
        }

        // Preserve RGB; set Alpha = relative luminance (Rec.709)
        D2D1_MATRIX_5X4_F cm{};
        cm._11 = 1.0f; cm._22 = 1.0f; cm._33 = 1.0f;
        cm._14 = 0.2126f; cm._24 = 0.7152f; cm._34 = 0.0722f;
        pane->colorMatrix->SetMatrix(cm);

        pane->tableTransfer->SetRedDisable(TRUE);
        pane->tableTransfer->SetGreenDisable(TRUE);
        pane->tableTransfer->SetBlueDisable(TRUE);
        pane->tableTransfer->SetAlphaDisable(FALSE);
        pane->tableTransfer->SetClampOutput(TRUE);
        pane->tableTransfer->SetInput(0, pane->colorMatrix.Get(), 0);
        // Source-In: original RGB source * Luminance->TableTransfer alpha mask (prevents color shifts)
        pane->compositeEffect->SetMode(D2D1_COMPOSITE_MODE_SOURCE_IN);
        pane->compositeEffect->SetInput(0, nullptr, 0);
        pane->compositeEffect->SetInput(1, pane->tableTransfer.Get(), 0);

        pane->thumbContainerVisual->SetOpacity(1.0f);
        pane->cachedUniformOpacity = 1.0f;
        ApplyForegroundBlend(*pane, isLight, style, keying);
        pane->rootVisual->AddVisual(pane->thumbContainerVisual.Get(), TRUE, pane->tintVisual.Get());

        RECT initRaw = RawBounds(targetHwnd);
        RECT initVis = VisibleBounds(targetHwnd);
        RECT rcDest{}, rcSrc{};
        ComputeThumbnailRects(targetHwnd, initRaw, initVis, rcDest, rcSrc);
        if (!AttachSharedThumbnail(*pane, rcDest, rcSrc))
        {
            DestroyPane(pane);
            return nullptr;
        }
    }

    // Foreground blend (uniform opacity for light, luminance keying for dark) is set up above.

    pane->target->SetRoot(pane->rootVisual.Get());
    return pane;
}

void GlassCompositor::DestroyPane(std::unique_ptr<PaneVisualTree>& pane)
{
    if (!pane) return;
    DetachSharedThumbnail(*pane);
    if (pane->target) pane->target->SetRoot(nullptr);
    pane->compositeEffect.Reset();
    pane->tableTransfer.Reset();
    pane->colorMatrix.Reset();
    pane->thumbContainerVisual.Reset();
    pane->tintScale.Reset();
    pane->tintSurface.Reset();
    pane->tintVisual.Reset();
    pane->wallpaperScale.Reset();
    pane->wallpaperVisual.Reset();
    pane->rootClip.Reset();
    pane->rootVisual.Reset();
    pane->target.Reset();
    if (pane->paneHwnd && IsWindow(pane->paneHwnd))
    {
        DestroyWindow(pane->paneHwnd);
    }
    pane->paneHwnd = nullptr;
    pane.reset();
    if (dcompDevice_) dcompDevice_->Commit();
}

bool GlassCompositor::UpdatePaneGeometry(
    PaneVisualTree& pane,
    const RECT& rawRect,
    const RECT& visRect,
    UINT dpi,
    bool isMaximized,
    float cornerRadiusDip)
{
    if (!initialized_) return false;
    LONG visW = (std::max)(1L, visRect.right - visRect.left);
    LONG visH = (std::max)(1L, visRect.bottom - visRect.top);

    float rad = isMaximized ? 0.0f : cornerRadiusDip * (static_cast<float>(dpi) / 96.0f);
    pane.rootClip->SetLeft(0.0f);
    pane.rootClip->SetTop(0.0f);
    pane.rootClip->SetRight(static_cast<float>(visW));
    pane.rootClip->SetBottom(static_cast<float>(visH));
    pane.rootClip->SetTopLeftRadiusX(rad);
    pane.rootClip->SetTopLeftRadiusY(rad);
    pane.rootClip->SetTopRightRadiusX(rad);
    pane.rootClip->SetTopRightRadiusY(rad);
    pane.rootClip->SetBottomLeftRadiusX(rad);
    pane.rootClip->SetBottomLeftRadiusY(rad);
    pane.rootClip->SetBottomRightRadiusX(rad);
    pane.rootClip->SetBottomRightRadiusY(rad);

    RECT vs = wallpaper_.VirtualScreenRect();
    pane.wallpaperVisual->SetOffsetX(static_cast<float>(vs.left - visRect.left));
    pane.wallpaperVisual->SetOffsetY(static_cast<float>(vs.top - visRect.top));

    pane.tintScale->SetScaleX(static_cast<float>(visW));
    pane.tintScale->SetScaleY(static_cast<float>(visH) / 64.0f);

    if (!pane.isBehind)
    {
        RECT rcDest{}, rcSrc{};
        ComputeThumbnailRects(pane.targetHwnd, rawRect, visRect, rcDest, rcSrc);
        if (pane.thumbnailAttached &&
            RectEquals(rcDest, pane.lastThumbDest) &&
            RectEquals(rcSrc, pane.lastThumbSrc))
        {
            pane.lastThumbUpdateHr = S_OK;
            return true;
        }
        return AttachSharedThumbnail(pane, rcDest, rcSrc);
    }

    return true;
}

void GlassCompositor::UpdatePaneStyle(
    PaneVisualTree& pane,
    bool focused,
    const GlassStyle& style,
    const KeyingConfig& keying)
{
    RedrawTintSurface(pane, TintColorFor(pane.isLight, style), style.tintOpacity, style.sheenAlpha);
    (void)focused;
    if (!pane.isBehind)
    {
        ApplyForegroundBlend(pane, pane.isLight, style, keying);
    }
}

void GlassCompositor::UpdatePaneTheme(
    PaneVisualTree& pane,
    bool isLight,
    bool focused,
    const GlassStyle& style,
    const KeyingConfig& keying)
{
    if (isLight) wallpaper_.EnsureLightSurfaceReady();
    if (pane.isLight != isLight)
    {
        pane.isLight = isLight;
        if (pane.wallpaperVisual)
        {
            pane.wallpaperVisual->SetContent(isLight ? wallpaper_.LightSurface() : wallpaper_.DarkSurface());
        }
    }
    UpdatePaneStyle(pane, focused, style, keying);
}

bool GlassCompositor::Commit()
{
    if (!dcompDevice_) return false;
    return SUCCEEDED(dcompDevice_->Commit());
}

WindowTheme GlassCompositor::DetectWindowTheme(HWND hwnd, double lightMedianThreshold)
{
    if (!hwnd || !IsWindow(hwnd)) return WindowTheme::Dark;

    RECT wr{};
    if (GetWindowRect(hwnd, &wr))
    {
        int w = (std::min)(1600, (std::max)(1, static_cast<int>(wr.right - wr.left)));
        int h = (std::min)(1200, (std::max)(1, static_cast<int>(wr.bottom - wr.top)));
        if (w >= 64 && h >= 64)
        {
            HDC memDc = CreateCompatibleDC(nullptr);
            if (memDc)
            {
                BITMAPINFO bmi{};
                bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
                bmi.bmiHeader.biWidth = w;
                bmi.bmiHeader.biHeight = -h;
                bmi.bmiHeader.biPlanes = 1;
                bmi.bmiHeader.biBitCount = 32;
                bmi.bmiHeader.biCompression = BI_RGB;
                void* raw = nullptr;
                HBITMAP dib = CreateDIBSection(memDc, &bmi, DIB_RGB_COLORS, &raw, nullptr, 0);
                if (dib && raw)
                {
                    HGDIOBJ old = SelectObject(memDc, dib);
                    BOOL ok = PrintWindow(hwnd, memDc, PW_RENDERFULLCONTENT);
                    if (!ok) ok = PrintWindow(hwnd, memDc, 0);
                    GdiFlush();

                    if (ok)
                    {
                        const uint32_t* px = static_cast<const uint32_t*>(raw);
                        std::vector<double> lumas;
                        lumas.reserve(96);
                        int nonBlack = 0;
                        for (int gy = 0; gy < 8; ++gy)
                        {
                            int y = h * (20 + gy * 9) / 100;
                            y = std::clamp(y, 0, h - 1);
                            for (int gx = 0; gx < 12; ++gx)
                            {
                                int x = w * (15 + gx * 6) / 100;
                                x = std::clamp(x, 0, w - 1);
                                uint32_t c = px[static_cast<size_t>(y) * w + x];
                                uint8_t r = static_cast<uint8_t>((c >> 16) & 0xFF);
                                uint8_t g = static_cast<uint8_t>((c >> 8) & 0xFF);
                                uint8_t b = static_cast<uint8_t>(c & 0xFF);
                                if (r > 0 || g > 0 || b > 0) ++nonBlack;
                                double luma = (0.2126 * r + 0.7152 * g + 0.0722 * b) / 255.0;
                                lumas.push_back(luma);
                            }
                        }

                        if (nonBlack >= 12 && !lumas.empty())
                        {
                            std::nth_element(lumas.begin(), lumas.begin() + lumas.size() / 2, lumas.end());
                            double median = lumas[lumas.size() / 2];
                            SelectObject(memDc, old);
                            DeleteObject(dib);
                            DeleteDC(memDc);
                            return (median >= lightMedianThreshold) ? WindowTheme::Light : WindowTheme::Dark;
                        }
                    }
                    SelectObject(memDc, old);
                }
                if (dib) DeleteObject(dib);
                DeleteDC(memDc);
            }
        }
    }

    BOOL darkAttr = FALSE;
    if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &darkAttr, sizeof(darkAttr))))
    {
        return darkAttr ? WindowTheme::Dark : (IsSystemLightTheme() ? WindowTheme::Light : WindowTheme::Dark);
    }
    return WindowTheme::Dark;
}
} // namespace tw
