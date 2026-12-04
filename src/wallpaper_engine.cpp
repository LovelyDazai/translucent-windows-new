#include "wallpaper_engine.h"
#include "common.h"

#include <d2d1effects.h>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace tw
{
using Microsoft::WRL::ComPtr;

namespace
{
std::wstring ResolveStaticWallpaperPath(const WallpaperConfig& cfg)
{
    if (cfg.source == "file" && !cfg.file.empty())
    {
        std::wstring p = Utf8ToWide(cfg.file);
        if (GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES) return p;
    }

    wchar_t spiBuf[1024]{};
    if (SystemParametersInfoW(SPI_GETDESKWALLPAPER, ARRAYSIZE(spiBuf), spiBuf, 0) && spiBuf[0] != L'\0')
    {
        if (GetFileAttributesW(spiBuf) != INVALID_FILE_ATTRIBUTES) return std::wstring(spiBuf);
    }

    wchar_t appData[1024]{};
    DWORD n = GetEnvironmentVariableW(L"APPDATA", appData, ARRAYSIZE(appData));
    if (n > 0 && n < ARRAYSIZE(appData))
    {
        std::wstring transcoded = std::wstring(appData, n) + L"\\Microsoft\\Windows\\Themes\\TranscodedWallpaper";
        if (GetFileAttributesW(transcoded.c_str()) != INVALID_FILE_ATTRIBUTES) return transcoded;
    }
    return {};
}

const char* CaptureMethodName(int m)
{
    switch (m)
    {
    case 1: return "BitBlt";
    case 2: return "PrintWindow";
    case 3: return "ChildPrintWindow";
    default: return "Unknown";
    }
}
} // namespace

WallpaperEngine::~WallpaperEngine()
{
    Shutdown();
}

void WallpaperEngine::Shutdown()
{
    ReleaseCaptureBuffers();
    sourceBitmap_.Reset();
    grainBitmap_.Reset();
    darkSurface_.Reset();
    lightSurface_.Reset();
    wic_.Reset();
    dcompDevice_.Reset();
    d2dDevice_.Reset();
    d3dDevice_.Reset();
    liveHwnd_ = nullptr;
    liveMethod_ = CaptureMethod::Unknown;
    liveActive_ = false;
    liveLogged_ = false;
    hasFingerprint_ = false;
    lightRenderedOnce_ = false;
}

bool WallpaperEngine::Initialize(
    ID3D11Device* d3dDevice,
    ID2D1Device* d2dDevice,
    IDCompositionDevice3* dcompDevice,
    const WallpaperConfig& cfg)
{
    d3dDevice_ = d3dDevice;
    d2dDevice_ = d2dDevice;
    dcompDevice_ = dcompDevice;
    cfg_ = cfg;

    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic_));

    if (!CreateSurfaces()) return false;
    RefreshStatic(true);
    return true;
}

bool WallpaperEngine::CreateSurfaces()
{
    vsRect_ = VirtualScreen();
    int vsW = (std::max)(256, static_cast<int>(vsRect_.right - vsRect_.left));
    int vsH = (std::max)(256, static_cast<int>(vsRect_.bottom - vsRect_.top));
    srcW_ = (std::max)(128, (vsW + 1) / 2);
    srcH_ = (std::max)(128, (vsH + 1) / 2);
    if (vsW <= 4096 && vsH <= 4096)
    {
        scale_ = 1;
        surfW_ = (std::max)(128, vsW);
        surfH_ = (std::max)(128, vsH);
    }
    else
    {
        scale_ = 2;
        surfW_ = srcW_;
        surfH_ = srcH_;
    }

    darkSurface_.Reset();
    lightSurface_.Reset();
    grainBitmap_.Reset();

    HRESULT hr = dcompDevice_->CreateSurface(
        static_cast<UINT>(surfW_), static_cast<UINT>(surfH_),
        DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_IGNORE,
        &darkSurface_);
    if (FAILED(hr) || !darkSurface_)
    {
        Logger::Get().Warn("CreateSurface darkSurface failed hr=" + std::to_string(static_cast<long>(hr)));
        return false;
    }

    hr = dcompDevice_->CreateSurface(
        static_cast<UINT>(surfW_), static_cast<UINT>(surfH_),
        DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_IGNORE,
        &lightSurface_);
    if (FAILED(hr) || !lightSurface_)
    {
        Logger::Get().Warn("CreateSurface lightSurface failed hr=" + std::to_string(static_cast<long>(hr)));
        return false;
    }

    ComPtr<ID2D1DeviceContext> probeDc;
    POINT dummyOff{};
    if (SUCCEEDED(darkSurface_->BeginDraw(nullptr, IID_PPV_ARGS(&probeDc), &dummyOff)) && probeDc)
    {
        ComPtr<ID2D1Device> surfDev;
        probeDc->GetDevice(&surfDev);
        if (surfDev) d2dDevice_ = surfDev;
        darkSurface_->EndDraw();
    }
    return true;
}

bool WallpaperEngine::UploadBgraToSourceBitmap(const uint8_t* bgra, int w, int h, int strideBytes)
{
    if (!d2dDevice_ || !bgra || w <= 0 || h <= 0) return false;

    if (sourceBitmap_)
    {
        D2D1_SIZE_U sz = sourceBitmap_->GetPixelSize();
        if (static_cast<int>(sz.width) != w || static_cast<int>(sz.height) != h)
        {
            sourceBitmap_.Reset();
        }
    }

    if (!sourceBitmap_)
    {
        ComPtr<ID2D1DeviceContext> dc;
        if (FAILED(d2dDevice_->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc))) return false;
        D2D1_BITMAP_PROPERTIES1 props = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_NONE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE));
        HRESULT hr = dc->CreateBitmap(D2D1::SizeU(static_cast<UINT32>(w), static_cast<UINT32>(h)),
                                      bgra, static_cast<UINT32>(strideBytes), &props, &sourceBitmap_);
        return SUCCEEDED(hr) && sourceBitmap_;
    }

    D2D1_RECT_U dstRc = D2D1::RectU(0, 0, static_cast<UINT32>(w), static_cast<UINT32>(h));
    HRESULT hr = sourceBitmap_->CopyFromMemory(&dstRc, bgra, static_cast<UINT32>(strideBytes));
    return SUCCEEDED(hr);
}

bool WallpaperEngine::LoadStaticSourceBitmap()
{
    if (!wic_) return CreateFallbackBitmap();
    std::wstring path = ResolveStaticWallpaperPath(cfg_);
    if (path.empty()) return CreateFallbackBitmap();

    ComPtr<IWICBitmapDecoder> decoder;
    if (FAILED(wic_->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder)))
    {
        return CreateFallbackBitmap();
    }

    ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(decoder->GetFrame(0, &frame))) return CreateFallbackBitmap();

    ComPtr<IWICBitmapScaler> scaler;
    if (FAILED(wic_->CreateBitmapScaler(&scaler))) return CreateFallbackBitmap();
    if (FAILED(scaler->Initialize(frame.Get(), static_cast<UINT>(srcW_), static_cast<UINT>(srcH_), WICBitmapInterpolationModeFant)))
    {
        return CreateFallbackBitmap();
    }

    ComPtr<IWICFormatConverter> conv;
    if (FAILED(wic_->CreateFormatConverter(&conv))) return CreateFallbackBitmap();
    if (FAILED(conv->Initialize(scaler.Get(), GUID_WICPixelFormat32bppBGR, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)))
    {
        return CreateFallbackBitmap();
    }

    std::vector<uint8_t> buf(static_cast<size_t>(srcW_) * srcH_ * 4);
    if (FAILED(conv->CopyPixels(nullptr, static_cast<UINT>(srcW_ * 4), static_cast<UINT>(buf.size()), buf.data())))
    {
        return CreateFallbackBitmap();
    }
    Logger::Get().Info("Using static wallpaper: " + WideToUtf8(path));
    return UploadBgraToSourceBitmap(buf.data(), srcW_, srcH_, srcW_ * 4);
}

bool WallpaperEngine::CreateFallbackBitmap()
{
    std::vector<uint8_t> buf(static_cast<size_t>(srcW_) * srcH_ * 4);
    for (int y = 0; y < srcH_; ++y)
    {
        float ty = static_cast<float>(y) / static_cast<float>((std::max)(1, srcH_ - 1));
        uint8_t* row = buf.data() + static_cast<size_t>(y) * srcW_ * 4;
        for (int x = 0; x < srcW_; ++x)
        {
            float tx = static_cast<float>(x) / static_cast<float>((std::max)(1, srcW_ - 1));
            uint8_t r = static_cast<uint8_t>(24 + 44 * tx + 26 * (1.0f - ty));
            uint8_t g = static_cast<uint8_t>(38 + 38 * ty + 32 * (1.0f - tx));
            uint8_t b = static_cast<uint8_t>(68 + 70 * (1.0f - tx) + 34 * ty);
            row[x * 4 + 0] = b;
            row[x * 4 + 1] = g;
            row[x * 4 + 2] = r;
            row[x * 4 + 3] = 255;
        }
    }
    return UploadBgraToSourceBitmap(buf.data(), srcW_, srcH_, srcW_ * 4);
}

bool WallpaperEngine::EnsureGrainBitmap()
{
    if (grainBitmap_) return true;
    if (!d2dDevice_) return false;

    constexpr int kN = 256;
    std::vector<uint32_t> px(static_cast<size_t>(kN) * kN);
    for (int y = 0; y < kN; ++y)
    {
        for (int x = 0; x < kN; ++x)
        {
            uint32_t hash = static_cast<uint32_t>(x * 1973 + y * 9277) * 26699u;
            float noise = static_cast<float>((hash >> 16) & 255u) / 255.0f - 0.5f;
            int signedAmt = static_cast<int>(std::lround(noise * 6.0f));
            uint32_t a = static_cast<uint32_t>(signedAmt >= 0 ? signedAmt : -signedAmt);
            uint32_t c = signedAmt >= 0 ? a : 0u;
            px[static_cast<size_t>(y) * kN + x] = (a << 24) | (c << 16) | (c << 8) | c;
        }
    }

    ComPtr<ID2D1DeviceContext> dc;
    if (FAILED(d2dDevice_->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc))) return false;
    D2D1_BITMAP_PROPERTIES1 props = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_NONE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    HRESULT hr = dc->CreateBitmap(D2D1::SizeU(kN, kN), px.data(), kN * 4, &props, &grainBitmap_);
    return SUCCEEDED(hr) && grainBitmap_;
}

bool WallpaperEngine::RenderToOneSurface(IDCompositionSurface* surf, bool isLight)
{
    if (!surf || !sourceBitmap_) return false;

    ComPtr<ID2D1DeviceContext> dc;
    POINT offset{};
    HRESULT hr = surf->BeginDraw(nullptr, IID_PPV_ARGS(&dc), &offset);
    if (FAILED(hr) || !dc) return false;

    ComPtr<ID2D1Effect> blur;
    ComPtr<ID2D1Effect> lift;
    ComPtr<ID2D1Effect> sat;
    ComPtr<ID2D1Effect> mat;
    ComPtr<ID2D1Effect> scaleFx;
    bool ok = false;

    do
    {
        if (FAILED(dc->CreateEffect(CLSID_D2D1GaussianBlur, &blur))) break;
        if (FAILED(dc->CreateEffect(CLSID_D2D1TableTransfer, &lift))) break;
        if (FAILED(dc->CreateEffect(CLSID_D2D1Saturation, &sat))) break;
        if (FAILED(dc->CreateEffect(CLSID_D2D1ColorMatrix, &mat))) break;

        const D2D1_SIZE_U srcSz = sourceBitmap_->GetPixelSize();
        const float vsWidth = static_cast<float>((std::max)(1L, vsRect_.right - vsRect_.left));
        const float srcRatio = static_cast<float>(srcSz.width) / vsWidth;

        // DSH NEXT smoky frosted glass: full-screen sigma == blur_radius px (input may be half-res).
        blur->SetInput(0, sourceBitmap_.Get());
        float stdDev = (std::max)(0.8f, static_cast<float>(cfg_.blurRadius) * srcRatio);
        blur->SetValue(D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION, stdDev);
        blur->SetValue(D2D1_GAUSSIANBLUR_PROP_OPTIMIZATION, D2D1_GAUSSIANBLUR_OPTIMIZATION_BALANCED);
        blur->SetValue(D2D1_GAUSSIANBLUR_PROP_BORDER_MODE, D2D1_BORDER_MODE_HARD);

        // +12/255 lift (matches TranslucentWindows live.dll).
        float liftLut[64]{};
        for (int i = 0; i < 64; ++i)
        {
            float x = static_cast<float>(i) / 63.0f;
            liftLut[i] = std::clamp(x + 12.0f / 255.0f, 0.0f, 1.0f);
        }
        const BYTE* liftBytes = reinterpret_cast<const BYTE*>(liftLut);
        lift->SetInputEffect(0, blur.Get());
        lift->SetValue(D2D1_TABLETRANSFER_PROP_RED_TABLE, D2D1_PROPERTY_TYPE_ARRAY, liftBytes, sizeof(liftLut));
        lift->SetValue(D2D1_TABLETRANSFER_PROP_GREEN_TABLE, D2D1_PROPERTY_TYPE_ARRAY, liftBytes, sizeof(liftLut));
        lift->SetValue(D2D1_TABLETRANSFER_PROP_BLUE_TABLE, D2D1_PROPERTY_TYPE_ARRAY, liftBytes, sizeof(liftLut));
        lift->SetValue(D2D1_TABLETRANSFER_PROP_CLAMP_OUTPUT, TRUE);

        sat->SetInputEffect(0, lift.Get());
        sat->SetValue(D2D1_SATURATION_PROP_SATURATION, static_cast<float>(cfg_.saturation));

        // CRITICAL: keep m._44 = 1.0f and m._54 = 0.0f with CLAMP_OUTPUT=TRUE so premultiplied
        // alpha never doubles to 2.0 (which would cause 200% brightness overexposure!).
        D2D1_MATRIX_5X4_F m{};
        if (isLight && cfg_.lightClearActive)
        {
            // Light "clear" glass: bright frosted backdrop (mirror of the dark smoky one).
            // Keyed light windows only keep a fraction of their white background, so this
            // backdrop must already be light enough for dark text to stay readable.
            float mix = std::clamp(static_cast<float>(cfg_.lightClearMix), 0.0f, 0.85f);
            float scale = 1.0f - mix;
            m._11 = scale; m._22 = scale; m._33 = scale; m._44 = 1.0f;
            m._51 = (cfg_.lightClearColor.r / 255.0f) * mix;
            m._52 = (cfg_.lightClearColor.g / 255.0f) * mix;
            m._53 = (cfg_.lightClearColor.b / 255.0f) * mix;
            m._54 = 0.0f;
        }
        else if (isLight)
        {
            float mix = std::clamp(static_cast<float>(cfg_.lightBaseMix), 0.0f, 0.85f);
            float scale = 1.0f - mix;
            m._11 = scale; m._22 = scale; m._33 = scale; m._44 = 1.0f;
            m._51 = (cfg_.lightBaseColor.r / 255.0f) * mix;
            m._52 = (cfg_.lightBaseColor.g / 255.0f) * mix;
            m._53 = (cfg_.lightBaseColor.b / 255.0f) * mix;
            m._54 = 0.0f;
        }
        else
        {
            float mix = std::clamp(static_cast<float>(cfg_.darkBaseMix), 0.0f, 0.85f);
            float lumaCap = (cfg_.darkMaxLuma >= 0.29)
                ? 1.0f
                : (std::min)(1.0f, static_cast<float>(cfg_.darkMaxLuma) * 3.5f);
            float scale = (1.0f - mix) * lumaCap;
            m._11 = scale; m._22 = scale; m._33 = scale; m._44 = 1.0f;
            m._51 = (cfg_.darkBaseColor.r / 255.0f) * mix;
            m._52 = (cfg_.darkBaseColor.g / 255.0f) * mix;
            m._53 = (cfg_.darkBaseColor.b / 255.0f) * mix;
            m._54 = 0.0f;
        }

        // User brightness (wallpaper.dark_brightness / light_brightness, 1.00 = unchanged).
        //  < 1 : pure gain, darkens evenly.
        //  > 1 : gain + small lift so near-black wallpapers still brighten visibly
        //        (gain alone cannot lift 0.05 to anything meaningful).
        // Folded into the same matrix: out = (in * scale + offset) * b + lift.
        {
            const float b = std::clamp(static_cast<float>(isLight ? cfg_.lightBrightness : cfg_.darkBrightness), 0.30f, 2.00f);
            const float liftAmt = (b > 1.0f) ? (b - 1.0f) * 0.12f : 0.0f;
            m._11 *= b; m._22 *= b; m._33 *= b;
            m._51 = m._51 * b + liftAmt;
            m._52 = m._52 * b + liftAmt;
            m._53 = m._53 * b + liftAmt;
        }
        mat->SetInputEffect(0, sat.Get());
        mat->SetValue(D2D1_COLORMATRIX_PROP_COLOR_MATRIX, m);
        mat->SetValue(D2D1_COLORMATRIX_PROP_CLAMP_OUTPUT, TRUE);

        ComPtr<ID2D1Image> finalImage;
        mat->GetOutput(&finalImage);
        if (srcSz.width != static_cast<UINT32>(surfW_) || srcSz.height != static_cast<UINT32>(surfH_))
        {
            if (SUCCEEDED(dc->CreateEffect(CLSID_D2D1Scale, &scaleFx)))
            {
                scaleFx->SetInputEffect(0, mat.Get());
                scaleFx->SetValue(D2D1_SCALE_PROP_SCALE,
                    D2D1::Vector2F(static_cast<float>(surfW_) / static_cast<float>(srcSz.width),
                                   static_cast<float>(surfH_) / static_cast<float>(srcSz.height)));
                scaleFx->SetValue(D2D1_SCALE_PROP_INTERPOLATION_MODE, D2D1_SCALE_INTERPOLATION_MODE_LINEAR);
                scaleFx->SetValue(D2D1_SCALE_PROP_BORDER_MODE, D2D1_BORDER_MODE_HARD);
                scaleFx->GetOutput(&finalImage);
            }
        }

        const float fw = static_cast<float>(surfW_);
        const float fh = static_cast<float>(surfH_);
        dc->SetTransform(D2D1::Matrix3x2F::Translation(static_cast<float>(offset.x), static_cast<float>(offset.y)));
        dc->PushAxisAlignedClip(D2D1::RectF(0.0f, 0.0f, fw, fh), D2D1_ANTIALIAS_MODE_ALIASED);
        dc->DrawImage(finalImage.Get(), D2D1::Point2F(0.0f, 0.0f), D2D1_INTERPOLATION_MODE_LINEAR, D2D1_COMPOSITE_MODE_SOURCE_COPY);

        // Diagonal ambient tint (#2A2260 -> #1E232E)
        {
            D2D1_GRADIENT_STOP stops[3]{};
            stops[0] = { 0.0f, D2D1::ColorF(42.0f / 255.0f, 34.0f / 255.0f, 96.0f / 255.0f, 0.0f) };
            stops[1] = { 0.5f, D2D1::ColorF(36.0f / 255.0f, 35.0f / 255.0f, 71.0f / 255.0f, 0.046f) };
            stops[2] = { 1.0f, D2D1::ColorF(30.0f / 255.0f, 35.0f / 255.0f, 46.0f / 255.0f, 0.092f) };
            ComPtr<ID2D1GradientStopCollection> coll;
            ComPtr<ID2D1LinearGradientBrush> brush;
            if (SUCCEEDED(dc->CreateGradientStopCollection(stops, 3, &coll)) &&
                SUCCEEDED(dc->CreateLinearGradientBrush(
                    D2D1::LinearGradientBrushProperties(D2D1::Point2F(0.0f, 0.0f), D2D1::Point2F(fw, fh)),
                    coll.Get(), &brush)))
            {
                dc->FillRectangle(D2D1::RectF(0.0f, 0.0f, fw, fh), brush.Get());
            }
        }

        // 1:1 micro-grain overlay (hides gradient banding)
        if (EnsureGrainBitmap())
        {
            ComPtr<ID2D1BitmapBrush> grainBrush;
            D2D1_BITMAP_BRUSH_PROPERTIES bp = D2D1::BitmapBrushProperties(
                D2D1_EXTEND_MODE_WRAP, D2D1_EXTEND_MODE_WRAP, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
            if (SUCCEEDED(dc->CreateBitmapBrush(grainBitmap_.Get(), bp, &grainBrush)))
            {
                dc->FillRectangle(D2D1::RectF(0.0f, 0.0f, fw, fh), grainBrush.Get());
            }
        }

        dc->PopAxisAlignedClip();
        dc->SetTransform(D2D1::Matrix3x2F::Identity());
        ok = true;
    } while (false);

    surf->EndDraw();
    if (ok && isLight) lightRenderedOnce_ = true;
    return ok;
}

bool WallpaperEngine::RenderSurfaces(bool renderLight)
{
    lightRenderedOnce_ = false;
    bool okDark = RenderToOneSurface(darkSurface_.Get(), false);
    bool okLight = true;
    if (renderLight)
    {
        okLight = RenderToOneSurface(lightSurface_.Get(), true);
    }
    return okDark && okLight;
}

void WallpaperEngine::EnsureLightSurfaceReady()
{
    if (!lightRenderedOnce_ && sourceBitmap_)
    {
        RenderToOneSurface(lightSurface_.Get(), true);
    }
}

void WallpaperEngine::RefreshStatic(bool hasLightPanes)
{
    hasFingerprint_ = false;
    lightRenderedOnce_ = false;
    if (cfg_.source == "auto")
    {
        liveHwnd_ = FindWallpaperHost();
        liveMethod_ = CaptureMethod::Unknown;
        liveFailCount_ = 0;
        if (liveHwnd_)
        {
            bool rendered = false;
            if (CaptureFromWindow(liveHwnd_, rendered, hasLightPanes))
            {
                liveActive_ = true;
                return;
            }
        }
        liveActive_ = false;
    }

    if (LoadStaticSourceBitmap())
    {
        RenderSurfaces(hasLightPanes);
    }
}

void WallpaperEngine::UpdateConfig(const WallpaperConfig& cfg, bool hasLightPanes)
{
    bool sourceChanged = (cfg_.source != cfg.source || cfg_.file != cfg.file);
    cfg_ = cfg;
    hasFingerprint_ = false;
    lightRenderedOnce_ = false;
    if (cfg_.source != "auto")
    {
        liveActive_ = false;
        liveHwnd_ = nullptr;
        liveMethod_ = CaptureMethod::Unknown;
        ReleaseCaptureBuffers();
    }
    if (sourceChanged || !sourceBitmap_)
    {
        RefreshStatic(hasLightPanes);
    }
    else
    {
        RenderSurfaces(hasLightPanes);
    }
}

bool WallpaperEngine::HasDefView(HWND hwnd)
{
    return FindWindowExW(hwnd, nullptr, L"SHELLDLL_DefView", nullptr) != nullptr;
}

HWND WallpaperEngine::SelectWallpaperRenderer(HWND host)
{
    if (!host) return nullptr;
    HWND video = FindWindowExW(host, nullptr, L"WPEVideoWallpaper", nullptr);
    if (video && IsWindowVisible(video))
    {
        RECT hr{}, vr{};
        if (GetWindowRect(host, &hr) && GetWindowRect(video, &vr) &&
            hr.left == vr.left && hr.top == vr.top && hr.right == vr.right && hr.bottom == vr.bottom)
        {
            return video;
        }
    }
    return host;
}

HWND WallpaperEngine::FindWallpaperHost()
{
    HWND progman = FindWindowW(L"Progman", nullptr);
    if (progman)
    {
        HWND w = FindWindowExW(progman, nullptr, L"WorkerW", nullptr);
        while (w)
        {
            if (IsWindowVisible(w) && !HasDefView(w)) return SelectWallpaperRenderer(w);
            w = FindWindowExW(progman, w, L"WorkerW", nullptr);
        }
    }

    HWND best = nullptr;
    HWND prev = nullptr;
    for (;;)
    {
        HWND w = FindWindowExW(nullptr, prev, L"WorkerW", nullptr);
        if (!w) break;
        prev = w;
        if (!IsWindowVisible(w)) continue;
        if (HasDefView(w)) continue;
        best = w;
    }
    if (best) return SelectWallpaperRenderer(best);

    if (progman && IsWindowVisible(progman) && !HasDefView(progman))
    {
        return progman;
    }
    return nullptr;
}

HWND WallpaperEngine::FindLargeChildWindow(HWND parent, int parentW, int parentH)
{
    struct Search { HWND found = nullptr; int minW; int minH; } ctx{ nullptr, parentW * 9 / 10, parentH * 9 / 10 };
    EnumChildWindows(parent, [](HWND ch, LPARAM lp) -> BOOL {
        auto* s = reinterpret_cast<Search*>(lp);
        if (!IsWindowVisible(ch)) return TRUE;
        RECT r{};
        if (GetWindowRect(ch, &r) && (r.right - r.left) >= s->minW && (r.bottom - r.top) >= s->minH)
        {
            s->found = ch;
            return FALSE;
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&ctx));
    return ctx.found;
}

void WallpaperEngine::ReleaseCaptureBuffers()
{
    if (capDc_)
    {
        if (capOldBmp_) SelectObject(capDc_, capOldBmp_);
        if (capDib_) DeleteObject(capDib_);
        DeleteDC(capDc_);
    }
    capDc_ = nullptr;
    capDib_ = nullptr;
    capOldBmp_ = nullptr;
    capBits_ = nullptr;
    capW_ = 0;
    capH_ = 0;

    if (pwDc_)
    {
        if (pwOldBmp_) SelectObject(pwDc_, pwOldBmp_);
        if (pwDib_) DeleteObject(pwDib_);
        DeleteDC(pwDc_);
    }
    pwDc_ = nullptr;
    pwDib_ = nullptr;
    pwOldBmp_ = nullptr;
    pwBits_ = nullptr;
    pwW_ = 0;
    pwH_ = 0;
}

bool WallpaperEngine::EnsureCapBuffer()
{
    if (capDc_ && capBits_ && capW_ == srcW_ && capH_ == srcH_) return true;
    if (capDc_)
    {
        if (capOldBmp_) SelectObject(capDc_, capOldBmp_);
        if (capDib_) DeleteObject(capDib_);
        DeleteDC(capDc_);
        capDc_ = nullptr;
        capDib_ = nullptr;
        capOldBmp_ = nullptr;
        capBits_ = nullptr;
    }

    capDc_ = CreateCompatibleDC(nullptr);
    if (!capDc_) return false;

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = srcW_;
    bmi.bmiHeader.biHeight = -srcH_;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void* raw = nullptr;
    capDib_ = CreateDIBSection(capDc_, &bmi, DIB_RGB_COLORS, &raw, nullptr, 0);
    if (!capDib_ || !raw)
    {
        DeleteDC(capDc_);
        capDc_ = nullptr;
        capDib_ = nullptr;
        return false;
    }
    capOldBmp_ = SelectObject(capDc_, capDib_);
    capBits_ = static_cast<uint32_t*>(raw);
    capW_ = srcW_;
    capH_ = srcH_;
    return true;
}

bool WallpaperEngine::EnsurePwBuffer(int w, int h)
{
    if (pwDc_ && pwBits_ && pwW_ == w && pwH_ == h) return true;
    if (pwDc_)
    {
        if (pwOldBmp_) SelectObject(pwDc_, pwOldBmp_);
        if (pwDib_) DeleteObject(pwDib_);
        DeleteDC(pwDc_);
        pwDc_ = nullptr;
        pwDib_ = nullptr;
        pwOldBmp_ = nullptr;
        pwBits_ = nullptr;
        pwW_ = 0;
        pwH_ = 0;
    }

    pwDc_ = CreateCompatibleDC(nullptr);
    if (!pwDc_) return false;

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void* raw = nullptr;
    pwDib_ = CreateDIBSection(pwDc_, &bmi, DIB_RGB_COLORS, &raw, nullptr, 0);
    if (!pwDib_ || !raw)
    {
        DeleteDC(pwDc_);
        pwDc_ = nullptr;
        pwDib_ = nullptr;
        return false;
    }
    pwOldBmp_ = SelectObject(pwDc_, pwDib_);
    pwBits_ = static_cast<uint32_t*>(raw);
    pwW_ = w;
    pwH_ = h;
    return true;
}

bool WallpaperEngine::IsDibNonBlank(const uint32_t* bits, int w, int h)
{
    if (!bits || w <= 0 || h <= 0) return false;
    for (int gy = 1; gy <= 16; ++gy)
    {
        int y = h * gy / 17;
        const uint32_t* row = bits + static_cast<size_t>(y) * w;
        for (int gx = 1; gx <= 24; ++gx)
        {
            int x = w * gx / 25;
            if ((row[x] & 0x00FFFFFFu) != 0) return true;
        }
    }
    return false;
}

uint64_t WallpaperEngine::ComputeFingerprint(const uint32_t* bits, int w, int h)
{
    uint64_t hash = 14695981039346656037ULL;
    for (int gy = 0; gy < 10; ++gy)
    {
        int y = h * (gy * 2 + 1) / 20;
        const uint32_t* row = bits + static_cast<size_t>(y) * w;
        for (int gx = 0; gx < 16; ++gx)
        {
            int x = w * (gx * 2 + 1) / 32;
            uint32_t c = row[x] & 0x00FFFFFFu;
            hash ^= c;
            hash *= 1099511628211ULL;
        }
    }
    return hash;
}

bool WallpaperEngine::TryBitBltCapture(HWND target, int w, int h)
{
    if (!EnsureCapBuffer()) return false;
    HDC wndDc = GetWindowDC(target);
    if (!wndDc) return false;
    SetStretchBltMode(capDc_, COLORONCOLOR);
    BOOL ok = StretchBlt(capDc_, 0, 0, srcW_, srcH_, wndDc, 0, 0, w, h, SRCCOPY);
    ReleaseDC(target, wndDc);
    if (!ok) return false;
    return IsDibNonBlank(capBits_, srcW_, srcH_);
}

bool WallpaperEngine::TryPrintWindowCapture(HWND target, int w, int h)
{
    if (!EnsureCapBuffer() || !EnsurePwBuffer(w, h)) return false;
    std::memset(pwBits_, 0, static_cast<size_t>(w) * h * 4);
    BOOL ok = PrintWindow(target, pwDc_, PW_RENDERFULLCONTENT);
    GdiFlush();
    if (!ok || !IsDibNonBlank(pwBits_, w, h)) return false;

    SetStretchBltMode(capDc_, COLORONCOLOR);
    if (!StretchBlt(capDc_, 0, 0, srcW_, srcH_, pwDc_, 0, 0, w, h, SRCCOPY))
    {
        return false;
    }
    return IsDibNonBlank(capBits_, srcW_, srcH_);
}

bool WallpaperEngine::CaptureHostInternal(HWND host, CaptureMethod& methodUsed)
{
    if (!host || !IsWindow(host) || !IsWindowVisible(host)) return false;
    RECT wr{};
    if (!GetWindowRect(host, &wr)) return false;
    int w = wr.right - wr.left;
    int h = wr.bottom - wr.top;
    if (w < 64 || h < 64) return false;

    if (methodUsed == CaptureMethod::BitBlt && TryBitBltCapture(host, w, h)) return true;
    if (methodUsed == CaptureMethod::PrintWindow && TryPrintWindowCapture(host, w, h)) return true;
    if (methodUsed == CaptureMethod::ChildPrintWindow)
    {
        HWND ch = FindLargeChildWindow(host, w, h);
        if (ch && (TryBitBltCapture(ch, w, h) || TryPrintWindowCapture(ch, w, h))) return true;
    }

    if (TryBitBltCapture(host, w, h))
    {
        methodUsed = CaptureMethod::BitBlt;
        return true;
    }
    if (TryPrintWindowCapture(host, w, h))
    {
        methodUsed = CaptureMethod::PrintWindow;
        return true;
    }
    HWND ch = FindLargeChildWindow(host, w, h);
    if (ch && (TryBitBltCapture(ch, w, h) || TryPrintWindowCapture(ch, w, h)))
    {
        methodUsed = CaptureMethod::ChildPrintWindow;
        return true;
    }
    return false;
}

bool WallpaperEngine::CaptureFromWindow(HWND hwnd, bool& outRenderedNewFrame, bool hasLightPanes)
{
    outRenderedNewFrame = false;
    CaptureMethod method = liveMethod_;
    if (!CaptureHostInternal(hwnd, method)) return false;
    liveMethod_ = method;

    if (!liveLogged_)
    {
        liveLogged_ = true;
        Logger::Get().Info("Live wallpaper captured: host=0x" +
            std::to_string(reinterpret_cast<uintptr_t>(hwnd)) +
            " class=" + ClassName(hwnd) +
            " method=" + CaptureMethodName(static_cast<int>(method)));
    }

    uint64_t fp = ComputeFingerprint(capBits_, srcW_, srcH_);
    if (hasFingerprint_ && fp == lastFingerprint_)
    {
        return true; // Frame unchanged; skip GPU upload + blur
    }

    if (!UploadBgraToSourceBitmap(reinterpret_cast<const uint8_t*>(capBits_), srcW_, srcH_, srcW_ * 4))
    {
        return false;
    }
    if (!RenderSurfaces(hasLightPanes)) return false;

    lastFingerprint_ = fp;
    hasFingerprint_ = true;
    outRenderedNewFrame = true;
    return true;
}

bool WallpaperEngine::TickLive(bool hasLightPanes)
{
    if (cfg_.source != "auto") return false;

    DWORD now = GetTickCount();
    int targetFps = (liveMethod_ == CaptureMethod::BitBlt) ? cfg_.liveFps : (std::min)(cfg_.liveFps, 15);
    DWORD minInterval = static_cast<DWORD>(1000 / (std::max)(5, targetFps));
    if (now - lastLiveTick_ < minInterval) return false;
    lastLiveTick_ = now;

    if (!liveHwnd_ || !IsWindow(liveHwnd_) || !IsWindowVisible(liveHwnd_))
    {
        liveHwnd_ = FindWallpaperHost();
        liveMethod_ = CaptureMethod::Unknown;
        if (!liveHwnd_) return false;
    }

    bool rendered = false;
    if (!CaptureFromWindow(liveHwnd_, rendered, hasLightPanes))
    {
        liveFailCount_++;
        if (liveFailCount_ >= 10)
        {
            liveActive_ = false;
            liveFailCount_ = 0;
            liveHwnd_ = nullptr;
            liveMethod_ = CaptureMethod::Unknown;
        }
        return false;
    }

    liveFailCount_ = 0;
    liveActive_ = true;
    return rendered;
}
} // namespace tw
