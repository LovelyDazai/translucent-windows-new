#include <windows.h>
#include <d2d1.h>
#include <wincodec.h>
#include <objbase.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

template <typename T>
class ComPtr {
public:
    ComPtr() = default;
    ~ComPtr() { Reset(); }
    ComPtr(const ComPtr&) = delete;
    ComPtr& operator=(const ComPtr&) = delete;

    ComPtr(ComPtr&& other) noexcept : ptr_(other.ptr_) { other.ptr_ = nullptr; }
    ComPtr& operator=(ComPtr&& other) noexcept {
        if (this != &other) {
            Reset();
            ptr_ = other.ptr_;
            other.ptr_ = nullptr;
        }
        return *this;
    }

    T* Get() const { return ptr_; }
    T** Put() {
        Reset();
        return &ptr_;
    }
    T* operator->() const { return ptr_; }
    explicit operator bool() const { return ptr_ != nullptr; }

    void Reset() {
        if (ptr_) {
            ptr_->Release();
            ptr_ = nullptr;
        }
    }

private:
    T* ptr_ = nullptr;
};

#pragma pack(push, 1)
struct IconDir {
    uint16_t idReserved;
    uint16_t idType;
    uint16_t idCount;
};

struct IconDirEntry {
    uint8_t  bWidth;
    uint8_t  bHeight;
    uint8_t  bColorCount;
    uint8_t  bReserved;
    uint16_t wPlanes;
    uint16_t wBitCount;
    uint32_t dwBytesInRes;
    uint32_t dwImageOffset;
};
#pragma pack(pop)

D2D1_COLOR_F Rgba(uint8_t r, uint8_t g, uint8_t b, float a = 1.0f) {
    return D2D1::ColorF(r / 255.0f, g / 255.0f, b / 255.0f, a);
}

bool CreateLinearBrush(
    ID2D1RenderTarget* rt,
    D2D1_POINT_2F start,
    D2D1_POINT_2F end,
    const D2D1_GRADIENT_STOP* stops,
    UINT32 count,
    ComPtr<ID2D1LinearGradientBrush>& outBrush) {
    ComPtr<ID2D1GradientStopCollection> collection;
    if (FAILED(rt->CreateGradientStopCollection(stops, count, collection.Put()))) {
        return false;
    }
    return SUCCEEDED(rt->CreateLinearGradientBrush(
        D2D1::LinearGradientBrushProperties(start, end),
        collection.Get(),
        outBrush.Put()));
}

bool CreateRadialBrush(
    ID2D1RenderTarget* rt,
    D2D1_POINT_2F center,
    float radiusX,
    float radiusY,
    const D2D1_GRADIENT_STOP* stops,
    UINT32 count,
    ComPtr<ID2D1RadialGradientBrush>& outBrush) {
    ComPtr<ID2D1GradientStopCollection> collection;
    if (FAILED(rt->CreateGradientStopCollection(stops, count, collection.Put()))) {
        return false;
    }
    return SUCCEEDED(rt->CreateRadialGradientBrush(
        D2D1::RadialGradientBrushProperties(center, D2D1::Point2F(0.0f, 0.0f), radiusX, radiusY),
        collection.Get(),
        outBrush.Put()));
}

void DrawStarlight(ID2D1RenderTarget* rt, ID2D1Factory* factory, float cx, float cy, float r, float alpha) {
    ComPtr<ID2D1PathGeometry> path;
    if (FAILED(factory->CreatePathGeometry(path.Put()))) {
        return;
    }
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(path->Open(sink.Put()))) {
        return;
    }
    const float k = r * 0.22f;
    sink->BeginFigure(D2D1::Point2F(cx, cy - r), D2D1_FIGURE_BEGIN_FILLED);
    sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(D2D1::Point2F(cx + k, cy - k), D2D1::Point2F(cx + r, cy)));
    sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(D2D1::Point2F(cx + k, cy + k), D2D1::Point2F(cx, cy + r)));
    sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(D2D1::Point2F(cx - k, cy + k), D2D1::Point2F(cx - r, cy)));
    sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(D2D1::Point2F(cx - k, cy - k), D2D1::Point2F(cx, cy - r)));
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    sink->Close();

    ComPtr<ID2D1SolidColorBrush> brush;
    if (SUCCEEDED(rt->CreateSolidColorBrush(Rgba(235, 250, 255, alpha), brush.Put()))) {
        rt->FillGeometry(path.Get(), brush.Get());
    }
}

bool RenderIconFrame(
    ID2D1Factory* d2dFactory,
    IWICImagingFactory* wicFactory,
    uint32_t size,
    std::vector<uint8_t>& outPng) {
    ComPtr<IWICBitmap> wicBitmap;
    if (FAILED(wicFactory->CreateBitmap(
            size,
            size,
            GUID_WICPixelFormat32bppPBGRA,
            WICBitmapCacheOnLoad,
            wicBitmap.Put()))) {
        return false;
    }

    D2D1_RENDER_TARGET_PROPERTIES rtProps = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_DEFAULT,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        96.0f,
        96.0f);

    ComPtr<ID2D1RenderTarget> rt;
    if (FAILED(d2dFactory->CreateWicBitmapRenderTarget(wicBitmap.Get(), rtProps, rt.Put()))) {
        return false;
    }

    const float scale = static_cast<float>(size) / 256.0f;
    // Keep thin strokes legible at small icon sizes (16/24 px)
    const float strokeBoost = (size <= 24) ? 2.4f : (size <= 48 ? 1.35f : 1.0f);

    rt->BeginDraw();
    rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    rt->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));
    rt->SetTransform(D2D1::Matrix3x2F::Scale(scale, scale));

    // 1. Rounded squircle backdrop
    const D2D1_ROUNDED_RECT squircle = D2D1::RoundedRect(
        D2D1::RectF(14.0f, 14.0f, 242.0f, 242.0f), 54.0f, 54.0f);

    ComPtr<ID2D1RoundedRectangleGeometry> squircleGeo;
    if (FAILED(d2dFactory->CreateRoundedRectangleGeometry(squircle, squircleGeo.Put()))) {
        return false;
    }

    const D2D1_GRADIENT_STOP bgStops[] = {
        {0.00f, Rgba(11, 16, 40, 1.0f)},
        {0.42f, Rgba(18, 34, 74, 1.0f)},
        {0.76f, Rgba(14, 78, 124, 1.0f)},
        {1.00f, Rgba(34, 206, 238, 1.0f)}
    };
    ComPtr<ID2D1LinearGradientBrush> bgBrush;
    if (!CreateLinearBrush(rt.Get(), D2D1::Point2F(20.0f, 20.0f), D2D1::Point2F(236.0f, 236.0f), bgStops, 4, bgBrush)) {
        return false;
    }
    rt->FillGeometry(squircleGeo.Get(), bgBrush.Get());

    // Clip internal glows & starlight to squircle
    ComPtr<ID2D1Layer> clipLayer;
    if (SUCCEEDED(rt->CreateLayer(clipLayer.Put()))) {
        rt->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), squircleGeo.Get()), clipLayer.Get());

        // Aurora cyan bloom in bottom-right
        const D2D1_GRADIENT_STOP auroraStops[] = {
            {0.0f, Rgba(92, 242, 255, 0.50f)},
            {0.55f, Rgba(56, 198, 244, 0.20f)},
            {1.0f, Rgba(30, 140, 220, 0.0f)}
        };
        ComPtr<ID2D1RadialGradientBrush> auroraBrush;
        if (CreateRadialBrush(rt.Get(), D2D1::Point2F(204.0f, 206.0f), 130.0f, 115.0f, auroraStops, 3, auroraBrush)) {
            rt->FillRectangle(D2D1::RectF(14.0f, 14.0f, 242.0f, 242.0f), auroraBrush.Get());
        }

        // Subtle cool indigo-cyan mist in top-left
        const D2D1_GRADIENT_STOP starGlowStops[] = {
            {0.0f, Rgba(110, 185, 255, 0.24f)},
            {1.0f, Rgba(40, 90, 180, 0.0f)}
        };
        ComPtr<ID2D1RadialGradientBrush> starGlowBrush;
        if (CreateRadialBrush(rt.Get(), D2D1::Point2F(64.0f, 52.0f), 110.0f, 95.0f, starGlowStops, 2, starGlowBrush)) {
            rt->FillRectangle(D2D1::RectF(14.0f, 14.0f, 242.0f, 242.0f), starGlowBrush.Get());
        }

        // Subtle starlight accents in dark sky region
        if (size >= 32) {
            DrawStarlight(rt.Get(), d2dFactory, 50.0f, 52.0f, 7.0f, 0.65f);
            DrawStarlight(rt.Get(), d2dFactory, 206.0f, 58.0f, 5.2f, 0.55f);
            DrawStarlight(rt.Get(), d2dFactory, 62.0f, 200.0f, 4.8f, 0.45f);
        }

        rt->PopLayer();
    }

    // Crisp squircle rim border so edges stay sharp on both light & dark backgrounds
    const D2D1_GRADIENT_STOP rimStops[] = {
        {0.0f, Rgba(165, 232, 255, 0.52f)},
        {0.5f, Rgba(92, 185, 240, 0.22f)},
        {1.0f, Rgba(135, 245, 255, 0.48f)}
    };
    ComPtr<ID2D1LinearGradientBrush> rimBrush;
    if (CreateLinearBrush(rt.Get(), D2D1::Point2F(14.0f, 14.0f), D2D1::Point2F(242.0f, 242.0f), rimStops, 3, rimBrush)) {
        rt->DrawGeometry(squircleGeo.Get(), rimBrush.Get(), 2.0f * strokeBoost);
    }

    // 2. Back translucent window silhouette (subtle depth layer)
    {
        const D2D1::Matrix3x2F backTransform =
            D2D1::Matrix3x2F::Rotation(-7.5f, D2D1::Point2F(112.0f, 114.0f)) *
            D2D1::Matrix3x2F::Scale(scale, scale);
        rt->SetTransform(backTransform);

        const D2D1_ROUNDED_RECT backCard = D2D1::RoundedRect(
            D2D1::RectF(44.0f, 52.0f, 182.0f, 168.0f), 20.0f, 20.0f);

        const D2D1_GRADIENT_STOP backStops[] = {
            {0.0f, Rgba(130, 210, 255, 0.24f)},
            {1.0f, Rgba(52, 128, 198, 0.14f)}
        };
        ComPtr<ID2D1LinearGradientBrush> backBrush;
        if (CreateLinearBrush(rt.Get(), D2D1::Point2F(44.0f, 52.0f), D2D1::Point2F(182.0f, 168.0f), backStops, 2, backBrush)) {
            rt->FillRoundedRectangle(backCard, backBrush.Get());
        }

        ComPtr<ID2D1SolidColorBrush> backBorder;
        if (SUCCEEDED(rt->CreateSolidColorBrush(Rgba(185, 232, 255, 0.36f), backBorder.Put()))) {
            rt->DrawRoundedRectangle(backCard, backBorder.Get(), 1.8f * strokeBoost);
        }
    }

    // 3. Foreground tilted/offset frosted-glass window card
    {
        const D2D1::Matrix3x2F frontTransform =
            D2D1::Matrix3x2F::Rotation(4.5f, D2D1::Point2F(138.0f, 138.0f)) *
            D2D1::Matrix3x2F::Scale(scale, scale);
        rt->SetTransform(frontTransform);

        const D2D1_RECT_F cardBounds = D2D1::RectF(62.0f, 76.0f, 214.0f, 198.0f);
        const D2D1_ROUNDED_RECT frontCard = D2D1::RoundedRect(cardBounds, 22.0f, 22.0f);

        // Soft layered shadow under the frosted card
        ComPtr<ID2D1SolidColorBrush> cardShadow1;
        ComPtr<ID2D1SolidColorBrush> cardShadow2;
        if (SUCCEEDED(rt->CreateSolidColorBrush(Rgba(4, 12, 30, 0.28f), cardShadow1.Put())) &&
            SUCCEEDED(rt->CreateSolidColorBrush(Rgba(4, 12, 30, 0.14f), cardShadow2.Put()))) {
            rt->FillRoundedRectangle(
                D2D1::RoundedRect(D2D1::RectF(62.0f, 84.0f, 214.0f, 206.0f), 22.0f, 22.0f),
                cardShadow1.Get());
            rt->FillRoundedRectangle(
                D2D1::RoundedRect(D2D1::RectF(59.0f, 88.0f, 217.0f, 212.0f), 24.0f, 24.0f),
                cardShadow2.Get());
        }

        ComPtr<ID2D1RoundedRectangleGeometry> frontGeo;
        if (FAILED(d2dFactory->CreateRoundedRectangleGeometry(frontCard, frontGeo.Put()))) {
            return false;
        }

        // Soft inner frost gradient
        const D2D1_GRADIENT_STOP frostStops[] = {
            {0.00f, Rgba(246, 252, 255, 0.62f)},
            {0.48f, Rgba(195, 236, 255, 0.38f)},
            {1.00f, Rgba(122, 214, 248, 0.24f)}
        };
        ComPtr<ID2D1LinearGradientBrush> frostBrush;
        if (!CreateLinearBrush(rt.Get(), D2D1::Point2F(62.0f, 76.0f), D2D1::Point2F(214.0f, 198.0f), frostStops, 3, frostBrush)) {
            return false;
        }
        rt->FillGeometry(frontGeo.Get(), frostBrush.Get());

        // Clipped interior details: specular sheen, frosted titlebar strip, subtle UI content bars, control dots
        ComPtr<ID2D1Layer> cardLayer;
        if (SUCCEEDED(rt->CreateLayer(cardLayer.Put()))) {
            rt->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), frontGeo.Get()), cardLayer.Get());

            // Subtle frosted titlebar band
            ComPtr<ID2D1SolidColorBrush> titleBarBrush;
            if (SUCCEEDED(rt->CreateSolidColorBrush(Rgba(255, 255, 255, 0.16f), titleBarBrush.Put()))) {
                rt->FillRectangle(D2D1::RectF(62.0f, 76.0f, 214.0f, 106.0f), titleBarBrush.Get());
            }

            // Diagonal glass refraction sheen
            const D2D1_GRADIENT_STOP sheenStops[] = {
                {0.00f, Rgba(255, 255, 255, 0.0f)},
                {0.42f, Rgba(255, 255, 255, 0.20f)},
                {0.58f, Rgba(255, 255, 255, 0.06f)},
                {1.00f, Rgba(255, 255, 255, 0.0f)}
            };
            ComPtr<ID2D1LinearGradientBrush> sheenBrush;
            if (CreateLinearBrush(rt.Get(), D2D1::Point2F(72.0f, 66.0f), D2D1::Point2F(192.0f, 204.0f), sheenStops, 4, sheenBrush)) {
                rt->FillRectangle(cardBounds, sheenBrush.Get());
            }

            // Hairline titlebar separator
            ComPtr<ID2D1SolidColorBrush> dividerBrush;
            if (SUCCEEDED(rt->CreateSolidColorBrush(Rgba(255, 255, 255, 0.24f), dividerBrush.Put()))) {
                rt->DrawLine(
                    D2D1::Point2F(62.0f, 106.0f),
                    D2D1::Point2F(214.0f, 106.0f),
                    dividerBrush.Get(),
                    1.2f * strokeBoost);
            }

            // 3 subtle window control dot accents in top-right
            const float dotY = 91.0f;
            const float dotRadius = (size <= 24) ? 4.5f : 3.6f;
            const D2D1_COLOR_F dotColors[3] = {
                Rgba(255, 255, 255, 0.55f),
                Rgba(255, 255, 255, 0.72f),
                Rgba(175, 245, 255, 0.92f)
            };
            const float dotXs[3] = {171.0f, 184.0f, 197.0f};
            for (int i = 0; i < 3; ++i) {
                ComPtr<ID2D1SolidColorBrush> dotBrush;
                if (SUCCEEDED(rt->CreateSolidColorBrush(dotColors[i], dotBrush.Put()))) {
                    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(dotXs[i], dotY), dotRadius, dotRadius), dotBrush.Get());
                }
            }

            // Clean translucent window content hints (keeps card recognizable as an app window)
            if (size >= 24) {
                ComPtr<ID2D1SolidColorBrush> pillBrush;
                ComPtr<ID2D1SolidColorBrush> lineBrush;
                if (SUCCEEDED(rt->CreateSolidColorBrush(Rgba(255, 255, 255, 0.42f), pillBrush.Put())) &&
                    SUCCEEDED(rt->CreateSolidColorBrush(Rgba(235, 250, 255, 0.28f), lineBrush.Put()))) {
                    rt->FillRoundedRectangle(
                        D2D1::RoundedRect(D2D1::RectF(80.0f, 124.0f, 150.0f, 136.0f), 6.0f, 6.0f),
                        pillBrush.Get());
                    rt->FillRoundedRectangle(
                        D2D1::RoundedRect(D2D1::RectF(80.0f, 148.0f, 186.0f, 158.0f), 5.0f, 5.0f),
                        lineBrush.Get());
                    rt->FillRoundedRectangle(
                        D2D1::RoundedRect(D2D1::RectF(80.0f, 168.0f, 164.0f, 178.0f), 5.0f, 5.0f),
                        lineBrush.Get());
                }
            }

            rt->PopLayer();
        }

        // Crisp specular top-left rim highlight fading around to bottom-right
        const D2D1_GRADIENT_STOP specStops[] = {
            {0.00f, Rgba(255, 255, 255, 0.96f)},
            {0.38f, Rgba(205, 244, 255, 0.72f)},
            {0.75f, Rgba(130, 222, 255, 0.34f)},
            {1.00f, Rgba(165, 240, 255, 0.52f)}
        };
        ComPtr<ID2D1LinearGradientBrush> specBrush;
        if (CreateLinearBrush(rt.Get(), D2D1::Point2F(62.0f, 76.0f), D2D1::Point2F(214.0f, 198.0f), specStops, 4, specBrush)) {
            rt->DrawGeometry(frontGeo.Get(), specBrush.Get(), 2.8f * strokeBoost);
        }
    }

    if (FAILED(rt->EndDraw())) {
        return false;
    }

    // Encode bitmap into an in-memory PNG stream
    ComPtr<IStream> memStream;
    if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, memStream.Put()))) {
        return false;
    }

    ComPtr<IWICBitmapEncoder> encoder;
    if (FAILED(wicFactory->CreateEncoder(GUID_ContainerFormatPng, nullptr, encoder.Put()))) {
        return false;
    }
    if (FAILED(encoder->Initialize(memStream.Get(), WICBitmapEncoderNoCache))) {
        return false;
    }

    ComPtr<IWICBitmapFrameEncode> frame;
    if (FAILED(encoder->CreateNewFrame(frame.Put(), nullptr))) {
        return false;
    }
    if (FAILED(frame->Initialize(nullptr))) {
        return false;
    }
    if (FAILED(frame->SetSize(size, size))) {
        return false;
    }

    WICPixelFormatGUID targetFmt = GUID_WICPixelFormat32bppBGRA;
    if (FAILED(frame->SetPixelFormat(&targetFmt))) {
        return false;
    }
    if (FAILED(frame->WriteSource(wicBitmap.Get(), nullptr))) {
        return false;
    }
    if (FAILED(frame->Commit())) {
        return false;
    }
    if (FAILED(encoder->Commit())) {
        return false;
    }

    STATSTG stat{};
    if (FAILED(memStream->Stat(&stat, STATFLAG_NONAME))) {
        return false;
    }
    const ULONGLONG byteCount = stat.cbSize.QuadPart;
    if (byteCount == 0 || byteCount > 64ULL * 1024ULL * 1024ULL) {
        return false;
    }

    LARGE_INTEGER zero{};
    if (FAILED(memStream->Seek(zero, STREAM_SEEK_SET, nullptr))) {
        return false;
    }

    outPng.resize(static_cast<size_t>(byteCount));
    ULONG bytesRead = 0;
    if (FAILED(memStream->Read(outPng.data(), static_cast<ULONG>(outPng.size()), &bytesRead)) ||
        bytesRead != outPng.size()) {
        return false;
    }

    return true;
}

bool WriteAllBytes(const wchar_t* path, const void* data, size_t size) {
    HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    DWORD written = 0;
    const BOOL ok = WriteFile(file, data, static_cast<DWORD>(size), &written, nullptr);
    CloseHandle(file);
    return ok != FALSE && written == size;
}

bool WriteMultiSizeIco(
    const wchar_t* path,
    const std::vector<uint32_t>& sizes,
    const std::vector<std::vector<uint8_t>>& pngFrames) {
    if (sizes.size() != pngFrames.size() || sizes.empty()) {
        return false;
    }

    const size_t headerBytes = sizeof(IconDir) + sizes.size() * sizeof(IconDirEntry);
    size_t totalBytes = headerBytes;
    for (const auto& frame : pngFrames) {
        totalBytes += frame.size();
    }

    std::vector<uint8_t> ico(totalBytes, 0);
    IconDir dir{};
    dir.idReserved = 0;
    dir.idType = 1;
    dir.idCount = static_cast<uint16_t>(sizes.size());
    std::memcpy(ico.data(), &dir, sizeof(dir));

    uint32_t offset = static_cast<uint32_t>(headerBytes);
    for (size_t i = 0; i < sizes.size(); ++i) {
        const uint32_t s = sizes[i];
        IconDirEntry entry{};
        entry.bWidth = (s >= 256) ? 0 : static_cast<uint8_t>(s);
        entry.bHeight = (s >= 256) ? 0 : static_cast<uint8_t>(s);
        entry.bColorCount = 0;
        entry.bReserved = 0;
        entry.wPlanes = 1;
        entry.wBitCount = 32;
        entry.dwBytesInRes = static_cast<uint32_t>(pngFrames[i].size());
        entry.dwImageOffset = offset;

        std::memcpy(ico.data() + sizeof(IconDir) + i * sizeof(IconDirEntry), &entry, sizeof(entry));
        std::memcpy(ico.data() + offset, pngFrames[i].data(), pngFrames[i].size());
        offset += entry.dwBytesInRes;
    }

    return WriteAllBytes(path, ico.data(), ico.size());
}

} // namespace

int wmain() {
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) {
        std::fprintf(stderr, "CoInitializeEx failed\n");
        return 1;
    }

    int exitCode = 0;
    {
        ComPtr<ID2D1Factory> d2dFactory;
        if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2dFactory.Put()))) {
            std::fprintf(stderr, "D2D1CreateFactory failed\n");
            CoUninitialize();
            return 1;
        }

        ComPtr<IWICImagingFactory> wicFactory;
        if (FAILED(CoCreateInstance(
                CLSID_WICImagingFactory,
                nullptr,
                CLSCTX_INPROC_SERVER,
                IID_PPV_ARGS(wicFactory.Put())))) {
            std::fprintf(stderr, "CoCreateInstance(WICImagingFactory) failed\n");
            CoUninitialize();
            return 1;
        }

        CreateDirectoryW(L"assets", nullptr);

        const std::vector<uint32_t> sizes = {16, 24, 32, 48, 64, 128, 256};
        std::vector<std::vector<uint8_t>> frames(sizes.size());

        for (size_t i = 0; i < sizes.size(); ++i) {
            if (!RenderIconFrame(d2dFactory.Get(), wicFactory.Get(), sizes[i], frames[i])) {
                std::fprintf(stderr, "Failed to render frame %u\n", sizes[i]);
                exitCode = 1;
                break;
            }
            std::printf("Rendered %ux%u PNG (%zu bytes)\n", sizes[i], sizes[i], frames[i].size());
        }

        if (exitCode == 0) {
            const auto& png256 = frames.back();
            if (!WriteAllBytes(L"assets\\app_icon.png", png256.data(), png256.size())) {
                std::fprintf(stderr, "Failed to write assets\\app_icon.png\n");
                exitCode = 1;
            } else {
                std::printf("Wrote assets\\app_icon.png (%zu bytes)\n", png256.size());
            }

            if (!WriteMultiSizeIco(L"assets\\app.ico", sizes, frames)) {
                std::fprintf(stderr, "Failed to write assets\\app.ico\n");
                exitCode = 1;
            } else {
                std::printf("Wrote assets\\app.ico (%zu frames)\n", frames.size());
            }
        }
    }

    CoUninitialize();
    return exitCode;
}
