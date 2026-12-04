#pragma once
#include "config.h"

#include <d2d1_1.h>
#include <d3d11.h>
#include <dcomp.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <cstdint>
#include <vector>

namespace tw
{
class WallpaperEngine
{
public:
    WallpaperEngine() = default;
    ~WallpaperEngine();

    bool Initialize(
        ID3D11Device* d3dDevice,
        ID2D1Device* d2dDevice,
        IDCompositionDevice3* dcompDevice,
        const WallpaperConfig& cfg);

    void UpdateConfig(const WallpaperConfig& cfg, bool hasLightPanes);
    void RefreshStatic(bool hasLightPanes);
    bool TickLive(bool hasLightPanes);
    void Shutdown();

    bool CaptureFromWindow(HWND hwnd, bool& outRenderedNewFrame, bool hasLightPanes);

    IDCompositionSurface* DarkSurface() const { return darkSurface_.Get(); }
    IDCompositionSurface* LightSurface() const { return lightSurface_.Get(); }
    RECT VirtualScreenRect() const { return vsRect_; }
    float ScaleFactor() const { return static_cast<float>(scale_); }
    bool IsLiveActive() const { return liveActive_; }
    void EnsureLightSurfaceReady();

private:
    enum class CaptureMethod
    {
        Unknown = 0,
        BitBlt = 1,
        PrintWindow = 2,
        ChildPrintWindow = 3,
    };

    WallpaperConfig cfg_;
    Microsoft::WRL::ComPtr<ID3D11Device> d3dDevice_;
    Microsoft::WRL::ComPtr<ID2D1Device> d2dDevice_;
    Microsoft::WRL::ComPtr<IDCompositionDevice3> dcompDevice_;
    Microsoft::WRL::ComPtr<IWICImagingFactory> wic_;

    Microsoft::WRL::ComPtr<IDCompositionSurface> darkSurface_;
    Microsoft::WRL::ComPtr<IDCompositionSurface> lightSurface_;
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> sourceBitmap_;
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> grainBitmap_;

    RECT vsRect_{};
    int surfW_ = 512;
    int surfH_ = 512;
    int srcW_ = 512;
    int srcH_ = 512;
    int scale_ = 2;
    bool lightRenderedOnce_ = false;

    // Live wallpaper state
    HWND liveHwnd_ = nullptr;
    CaptureMethod liveMethod_ = CaptureMethod::Unknown;
    bool liveActive_ = false;
    bool liveLogged_ = false;
    int liveFailCount_ = 0;
    DWORD lastLiveTick_ = 0;
    uint64_t lastFingerprint_ = 0;
    bool hasFingerprint_ = false;

    // Reusable downscaled staging DIB (surfW_ x surfH_)
    HDC capDc_ = nullptr;
    HBITMAP capDib_ = nullptr;
    HGDIOBJ capOldBmp_ = nullptr;
    uint32_t* capBits_ = nullptr;
    int capW_ = 0;
    int capH_ = 0;

    // Reusable full-size PrintWindow DIB (hostW x hostH)
    HDC pwDc_ = nullptr;
    HBITMAP pwDib_ = nullptr;
    HGDIOBJ pwOldBmp_ = nullptr;
    uint32_t* pwBits_ = nullptr;
    int pwW_ = 0;
    int pwH_ = 0;

    bool CreateSurfaces();
    bool LoadStaticSourceBitmap();
    bool CreateFallbackBitmap();
    bool UploadBgraToSourceBitmap(const uint8_t* bgra, int w, int h, int strideBytes);
    bool EnsureGrainBitmap();
    bool RenderSurfaces(bool renderLight);
    bool RenderToOneSurface(IDCompositionSurface* surf, bool isLight);

    bool EnsureCapBuffer();
    bool EnsurePwBuffer(int w, int h);
    void ReleaseCaptureBuffers();

    bool TryBitBltCapture(HWND target, int w, int h);
    bool TryPrintWindowCapture(HWND target, int w, int h);
    bool CaptureHostInternal(HWND host, CaptureMethod& methodUsed);

    static bool IsDibNonBlank(const uint32_t* bits, int w, int h);
    static uint64_t ComputeFingerprint(const uint32_t* bits, int w, int h);
    static bool HasDefView(HWND hwnd);
    static HWND SelectWallpaperRenderer(HWND host);
    static HWND FindWallpaperHost();
    static HWND FindLargeChildWindow(HWND parent, int parentW, int parentH);
};
} // namespace tw
