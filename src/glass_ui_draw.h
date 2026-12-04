#pragma once
// GlassUI renderer shared by the Control Center and the Installer.
// Pure Win32 GDI + WIC: signed-distance-field anti-aliased frosted glass cards, translucent
// buttons / checkboxes / sliders, crisp 1px specular rim and a blurred wallpaper backdrop.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objbase.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace glassui
{
struct Color
{
    float r = 0.0f; // 0..255
    float g = 0.0f;
    float b = 0.0f;
    float a = 1.0f; // 0..1
};

struct RectF
{
    float x0 = 0.0f;
    float y0 = 0.0f;
    float x1 = 0.0f;
    float y1 = 0.0f;
};

inline float Clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
inline float Lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float Smooth(float e0, float e1, float x)
{
    float t = Clamp01((x - e0) / (e1 - e0));
    return t * t * (3.0f - 2.0f * t);
}
inline Color Rgba(float r, float g, float b, float a) { return Color{ r, g, b, a }; }
inline Color FromRef(COLORREF c, float a = 1.0f)
{
    return Color{ static_cast<float>(GetRValue(c)), static_cast<float>(GetGValue(c)), static_cast<float>(GetBValue(c)), a };
}
inline Color MixColor(const Color& x, const Color& y, float t)
{
    return Color{ Lerp(x.r, y.r, t), Lerp(x.g, y.g, t), Lerp(x.b, y.b, t), Lerp(x.a, y.a, t) };
}
inline RectF ToRectF(const RECT& rc)
{
    return RectF{ static_cast<float>(rc.left), static_cast<float>(rc.top),
                  static_cast<float>(rc.right), static_cast<float>(rc.bottom) };
}

// 32-bit top-down DIB with an owned memory DC (opaque BGRX content).
class DibCanvas
{
public:
    HDC dc = nullptr;
    HBITMAP bmp = nullptr;
    HGDIOBJ oldBmp = nullptr;
    uint32_t* px = nullptr;
    int w = 0;
    int h = 0;

    DibCanvas() = default;
    DibCanvas(const DibCanvas&) = delete;
    DibCanvas& operator=(const DibCanvas&) = delete;
    ~DibCanvas() { Release(); }

    void Release()
    {
        if (dc)
        {
            if (oldBmp) SelectObject(dc, oldBmp);
            if (bmp) DeleteObject(bmp);
            DeleteDC(dc);
        }
        dc = nullptr;
        bmp = nullptr;
        oldBmp = nullptr;
        px = nullptr;
        w = 0;
        h = 0;
    }

    bool Resize(int nw, int nh)
    {
        if (nw <= 0 || nh <= 0) return false;
        if (dc && w == nw && h == nh) return true;
        Release();
        dc = CreateCompatibleDC(nullptr);
        if (!dc) return false;
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = nw;
        bmi.bmiHeader.biHeight = -nh;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr;
        bmp = CreateDIBSection(dc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!bmp || !bits)
        {
            Release();
            return false;
        }
        oldBmp = SelectObject(dc, bmp);
        px = static_cast<uint32_t*>(bits);
        w = nw;
        h = nh;
        std::memset(px, 0, static_cast<size_t>(nw) * static_cast<size_t>(nh) * 4u);
        return true;
    }

    void CopyAll(const DibCanvas& src)
    {
        if (!src.px || !Resize(src.w, src.h)) return;
        std::memcpy(px, src.px, static_cast<size_t>(w) * static_cast<size_t>(h) * 4u);
    }

    // Copies a (cw x ch) slice of src starting at (sx, sy); out-of-range coordinates clamp to the edge.
    void CopyFrom(const DibCanvas& src, int sx, int sy, int cw, int ch)
    {
        if (!src.px || src.w <= 0 || src.h <= 0 || !Resize(cw, ch)) return;
        for (int y = 0; y < ch; ++y)
        {
            int yy = std::clamp(sy + y, 0, src.h - 1);
            const uint32_t* srow = src.px + static_cast<size_t>(yy) * static_cast<size_t>(src.w);
            uint32_t* drow = px + static_cast<size_t>(y) * static_cast<size_t>(w);
            for (int x = 0; x < cw; ++x)
            {
                int xx = std::clamp(sx + x, 0, src.w - 1);
                drow[x] = srow[xx];
            }
        }
    }

    void Present(HDC dst, int dx, int dy) const
    {
        if (dc && dst) BitBlt(dst, dx, dy, w, h, dc, 0, 0, SRCCOPY);
    }

    COLORREF PixelRef(int x, int y) const
    {
        if (!px || w <= 0 || h <= 0) return RGB(0, 0, 0);
        x = std::clamp(x, 0, w - 1);
        y = std::clamp(y, 0, h - 1);
        uint32_t p = px[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)];
        return RGB((p >> 16) & 0xFF, (p >> 8) & 0xFF, p & 0xFF);
    }
};

inline void BlendPx(uint32_t& p, float r, float g, float b, float a)
{
    if (a <= 0.0f) return;
    if (a > 1.0f) a = 1.0f;
    float pr = static_cast<float>((p >> 16) & 0xFF);
    float pg = static_cast<float>((p >> 8) & 0xFF);
    float pb = static_cast<float>(p & 0xFF);
    pr += (r - pr) * a;
    pg += (g - pg) * a;
    pb += (b - pb) * a;
    uint32_t ur = static_cast<uint32_t>(std::clamp(pr + 0.5f, 0.0f, 255.0f));
    uint32_t ug = static_cast<uint32_t>(std::clamp(pg + 0.5f, 0.0f, 255.0f));
    uint32_t ub = static_cast<uint32_t>(std::clamp(pb + 0.5f, 0.0f, 255.0f));
    p = 0xFF000000u | (ur << 16) | (ug << 8) | ub;
}

inline float SdRoundRect(float px, float py, float x0, float y0, float x1, float y1, float rad)
{
    float cx = (x0 + x1) * 0.5f;
    float cy = (y0 + y1) * 0.5f;
    float hx = (x1 - x0) * 0.5f;
    float hy = (y1 - y0) * 0.5f;
    rad = (std::min)(rad, (std::min)(hx, hy));
    if (rad < 0.0f) rad = 0.0f;
    float qx = std::fabs(px - cx) - hx + rad;
    float qy = std::fabs(py - cy) - hy + rad;
    float ox = (std::max)(qx, 0.0f);
    float oy = (std::max)(qy, 0.0f);
    return std::sqrt(ox * ox + oy * oy) + (std::min)((std::max)(qx, qy), 0.0f) - rad;
}

struct Span
{
    int x0;
    int y0;
    int x1;
    int y1;
};

inline Span ClipSpan(const DibCanvas& cv, float fx0, float fy0, float fx1, float fy1)
{
    Span s;
    s.x0 = (std::max)(0, static_cast<int>(std::floor(fx0)));
    s.y0 = (std::max)(0, static_cast<int>(std::floor(fy0)));
    s.x1 = (std::min)(cv.w, static_cast<int>(std::ceil(fx1)));
    s.y1 = (std::min)(cv.h, static_cast<int>(std::ceil(fy1)));
    return s;
}

// Soft drop shadow that only shows outside of the (translucent) shape.
inline void DrawShadow(DibCanvas& cv, const RectF& rc, float rad, float dy, float blur, float alpha,
                       float sr = 15.0f, float sg = 23.0f, float sb = 42.0f)
{
    if (!cv.px || alpha <= 0.0f || blur <= 0.0f) return;
    float ext = blur * 1.1f + std::fabs(dy) + 2.0f;
    Span s = ClipSpan(cv, rc.x0 - ext, rc.y0 - ext, rc.x1 + ext, rc.y1 + ext);
    for (int y = s.y0; y < s.y1; ++y)
    {
        uint32_t* row = cv.px + static_cast<size_t>(y) * static_cast<size_t>(cv.w);
        float py = static_cast<float>(y) + 0.5f;
        for (int x = s.x0; x < s.x1; ++x)
        {
            float pxf = static_cast<float>(x) + 0.5f;
            float outer = Clamp01(SdRoundRect(pxf, py, rc.x0, rc.y0, rc.x1, rc.y1, rad) + 0.5f);
            if (outer <= 0.0f) continue;
            float d = SdRoundRect(pxf, py, rc.x0, rc.y0 + dy, rc.x1, rc.y1 + dy, rad);
            float a = alpha * (1.0f - Smooth(-blur * 0.5f, blur, d));
            BlendPx(row[x], sr, sg, sb, a * outer);
        }
    }
}

// Anti-aliased rounded rectangle filled with a vertical gradient (top -> bottom).
inline void FillGradient(DibCanvas& cv, const RectF& rc, float rad, const Color& top, const Color& bottom)
{
    if (!cv.px) return;
    float hgt = (std::max)(1.0f, rc.y1 - rc.y0);
    Span s = ClipSpan(cv, rc.x0 - 1.0f, rc.y0 - 1.0f, rc.x1 + 1.0f, rc.y1 + 1.0f);
    for (int y = s.y0; y < s.y1; ++y)
    {
        uint32_t* row = cv.px + static_cast<size_t>(y) * static_cast<size_t>(cv.w);
        float py = static_cast<float>(y) + 0.5f;
        float t = Clamp01((py - rc.y0) / hgt);
        Color c = MixColor(top, bottom, t);
        for (int x = s.x0; x < s.x1; ++x)
        {
            float d = SdRoundRect(static_cast<float>(x) + 0.5f, py, rc.x0, rc.y0, rc.x1, rc.y1, rad);
            float cov = Clamp01(0.5f - d);
            if (cov > 0.0f) BlendPx(row[x], c.r, c.g, c.b, c.a * cov);
        }
    }
}

// Anti-aliased ring along the shape edge with a diagonal 3-stop gradient (top-left -> bottom-right).
// inset > 0 moves the ring inside the shape, inset < 0 outside.
inline void StrokeGradient(DibCanvas& cv, const RectF& rc, float rad, float width, float inset,
                           const Color& c0, const Color& cm, const Color& c1)
{
    if (!cv.px) return;
    float ww = (std::max)(1.0f, rc.x1 - rc.x0);
    float hh = (std::max)(1.0f, rc.y1 - rc.y0);
    float center = -inset - width * 0.5f;
    Span s = ClipSpan(cv, rc.x0 - width - 2.0f, rc.y0 - width - 2.0f, rc.x1 + width + 2.0f, rc.y1 + width + 2.0f);
    for (int y = s.y0; y < s.y1; ++y)
    {
        uint32_t* row = cv.px + static_cast<size_t>(y) * static_cast<size_t>(cv.w);
        float py = static_cast<float>(y) + 0.5f;
        for (int x = s.x0; x < s.x1; ++x)
        {
            float pxf = static_cast<float>(x) + 0.5f;
            float d = SdRoundRect(pxf, py, rc.x0, rc.y0, rc.x1, rc.y1, rad);
            float cov = Clamp01(width * 0.5f + 0.5f - std::fabs(d - center));
            if (cov <= 0.0f) continue;
            float t = Clamp01(((pxf - rc.x0) / ww + (py - rc.y0) / hh) * 0.5f);
            Color c = (t < 0.5f) ? MixColor(c0, cm, t * 2.0f) : MixColor(cm, c1, (t - 0.5f) * 2.0f);
            BlendPx(row[x], c.r, c.g, c.b, c.a * cov);
        }
    }
}

inline void DrawAALine(DibCanvas& cv, float ax, float ay, float bx, float by, float width, const Color& c)
{
    if (!cv.px) return;
    float pad = width + 2.0f;
    Span s = ClipSpan(cv, (std::min)(ax, bx) - pad, (std::min)(ay, by) - pad, (std::max)(ax, bx) + pad, (std::max)(ay, by) + pad);
    float vx = bx - ax;
    float vy = by - ay;
    float len2 = (std::max)(vx * vx + vy * vy, 0.0001f);
    for (int y = s.y0; y < s.y1; ++y)
    {
        uint32_t* row = cv.px + static_cast<size_t>(y) * static_cast<size_t>(cv.w);
        float py = static_cast<float>(y) + 0.5f;
        for (int x = s.x0; x < s.x1; ++x)
        {
            float pxf = static_cast<float>(x) + 0.5f;
            float t = Clamp01(((pxf - ax) * vx + (py - ay) * vy) / len2);
            float dx = pxf - (ax + vx * t);
            float dy = py - (ay + vy * t);
            float d = std::sqrt(dx * dx + dy * dy);
            float cov = Clamp01(width * 0.5f + 0.5f - d);
            if (cov > 0.0f) BlendPx(row[x], c.r, c.g, c.b, c.a * cov);
        }
    }
}

inline void FillCircle(DibCanvas& cv, float cx, float cy, float rad, const Color& top, const Color& bottom)
{
    FillGradient(cv, RectF{ cx - rad, cy - rad, cx + rad, cy + rad }, rad, top, bottom);
}

// ---------------------------------------------------------------------------------------------
// GlassUI skins
// ---------------------------------------------------------------------------------------------

// Elevated frosted glass card: soft shadow, translucent fill, top glint, crisp 1px specular rim.
inline void DrawGlassCard(DibCanvas& cv, const RectF& rc, float rad, bool light, float elevation = 1.0f)
{
    if (light)
    {
        DrawShadow(cv, rc, rad, 6.0f * elevation, 18.0f * elevation, 0.11f * elevation, 30.0f, 41.0f, 59.0f);
        FillGradient(cv, rc, rad, Rgba(255, 255, 255, 0.60f), Rgba(255, 255, 255, 0.34f));
        FillGradient(cv, RectF{ rc.x0 + 1.0f, rc.y0 + 1.0f, rc.x1 - 1.0f, rc.y0 + (std::min)(30.0f, (rc.y1 - rc.y0) * 0.4f) },
                     (std::max)(0.0f, rad - 1.0f), Rgba(255, 255, 255, 0.26f), Rgba(255, 255, 255, 0.0f));
        StrokeGradient(cv, rc, rad, 1.0f, -1.0f, Rgba(100, 116, 139, 0.20f), Rgba(100, 116, 139, 0.16f), Rgba(100, 116, 139, 0.20f));
        StrokeGradient(cv, rc, rad, 1.0f, 0.0f, Rgba(255, 255, 255, 0.98f), Rgba(255, 255, 255, 0.36f), Rgba(255, 255, 255, 0.74f));
    }
    else
    {
        DrawShadow(cv, rc, rad, 6.0f * elevation, 20.0f * elevation, 0.40f * elevation, 0.0f, 0.0f, 0.0f);
        FillGradient(cv, rc, rad, Rgba(38, 52, 80, 0.58f), Rgba(18, 26, 44, 0.44f));
        FillGradient(cv, RectF{ rc.x0 + 1.0f, rc.y0 + 1.0f, rc.x1 - 1.0f, rc.y0 + (std::min)(30.0f, (rc.y1 - rc.y0) * 0.4f) },
                     (std::max)(0.0f, rad - 1.0f), Rgba(255, 255, 255, 0.08f), Rgba(255, 255, 255, 0.0f));
        StrokeGradient(cv, rc, rad, 1.0f, -1.0f, Rgba(0, 0, 0, 0.46f), Rgba(0, 0, 0, 0.40f), Rgba(0, 0, 0, 0.46f));
        StrokeGradient(cv, rc, rad, 1.0f, 0.0f, Rgba(255, 255, 255, 0.34f), Rgba(255, 255, 255, 0.09f), Rgba(255, 255, 255, 0.20f));
    }
}

// Recessed glass well (input capsule, slider track, switch track).
inline void DrawGlassInset(DibCanvas& cv, const RectF& rc, float rad, bool light)
{
    if (light)
    {
        FillGradient(cv, rc, rad, Rgba(30, 41, 59, 0.12f), Rgba(255, 255, 255, 0.34f));
        StrokeGradient(cv, rc, rad, 1.0f, 0.0f, Rgba(15, 23, 42, 0.26f), Rgba(15, 23, 42, 0.08f), Rgba(255, 255, 255, 0.90f));
    }
    else
    {
        FillGradient(cv, rc, rad, Rgba(0, 0, 0, 0.36f), Rgba(0, 0, 0, 0.16f));
        StrokeGradient(cv, rc, rad, 1.0f, 0.0f, Rgba(0, 0, 0, 0.55f), Rgba(0, 0, 0, 0.14f), Rgba(255, 255, 255, 0.16f));
    }
}

enum class GlassButtonKind { Secondary, Primary, Danger };

inline void DrawGlassButton(DibCanvas& cv, const RectF& rc, float rad, bool light, GlassButtonKind kind,
                            bool hovered, bool pressed, bool disabled, const Color& accent)
{
    float lift = pressed ? 0.35f : (hovered ? 1.0f : 0.7f);
    float ro = pressed ? 0.0f : 1.0f;
    RectF body = rc;
    if (pressed) { body.y0 += 1.0f; body.y1 += 1.0f; }

    if (disabled)
    {
        FillGradient(cv, body, rad, light ? Rgba(255, 255, 255, 0.22f) : Rgba(255, 255, 255, 0.05f),
                     light ? Rgba(255, 255, 255, 0.14f) : Rgba(255, 255, 255, 0.03f));
        StrokeGradient(cv, body, rad, 1.0f, 0.0f, Rgba(255, 255, 255, light ? 0.55f : 0.12f),
                       Rgba(255, 255, 255, 0.10f), Rgba(255, 255, 255, light ? 0.35f : 0.08f));
        return;
    }

    if (kind == GlassButtonKind::Primary)
    {
        DrawShadow(cv, body, rad, 3.0f * lift, 9.0f, 0.30f * lift * ro + 0.08f, accent.r * 0.55f, accent.g * 0.55f, accent.b * 0.55f);
        float k = hovered ? 1.0f : 0.0f;
        Color top = Rgba((std::min)(255.0f, accent.r + 46.0f + 18.0f * k), (std::min)(255.0f, accent.g + 46.0f + 18.0f * k),
                         (std::min)(255.0f, accent.b + 46.0f + 18.0f * k), 0.98f);
        Color bot = Rgba(accent.r * (pressed ? 0.78f : 0.92f), accent.g * (pressed ? 0.78f : 0.92f),
                         accent.b * (pressed ? 0.78f : 0.92f), 0.98f);
        FillGradient(cv, body, rad, top, bot);
        StrokeGradient(cv, body, rad, 1.0f, 0.0f, Rgba(255, 255, 255, 0.85f), Rgba(255, 255, 255, 0.22f), Rgba(255, 255, 255, 0.45f));
        return;
    }

    if (kind == GlassButtonKind::Danger)
    {
        DrawShadow(cv, body, rad, 3.0f * lift, 9.0f, 0.12f * lift, 120.0f, 20.0f, 30.0f);
        float k = hovered ? 0.10f : 0.0f;
        FillGradient(cv, body, rad, Rgba(248, 113, 113, (light ? 0.20f : 0.22f) + k), Rgba(220, 38, 38, (light ? 0.12f : 0.14f) + k));
        StrokeGradient(cv, body, rad, 1.0f, 0.0f, Rgba(255, 255, 255, light ? 0.75f : 0.26f),
                       Rgba(248, 113, 113, 0.35f), Rgba(248, 113, 113, 0.55f));
        return;
    }

    if (light)
    {
        DrawShadow(cv, body, rad, 3.0f * lift, 9.0f, 0.10f * lift, 30.0f, 41.0f, 59.0f);
        float k = (hovered ? 0.18f : 0.0f) - (pressed ? 0.12f : 0.0f);
        FillGradient(cv, body, rad, Rgba(255, 255, 255, 0.70f + k), Rgba(255, 255, 255, 0.44f + k));
        StrokeGradient(cv, body, rad, 1.0f, -1.0f, Rgba(100, 116, 139, 0.18f), Rgba(100, 116, 139, 0.14f), Rgba(100, 116, 139, 0.18f));
        StrokeGradient(cv, body, rad, 1.0f, 0.0f, Rgba(255, 255, 255, 0.98f), Rgba(255, 255, 255, 0.40f), Rgba(255, 255, 255, 0.78f));
        if (hovered)
        {
            StrokeGradient(cv, body, rad, 1.0f, 1.0f, Rgba(accent.r, accent.g, accent.b, 0.40f),
                           Rgba(accent.r, accent.g, accent.b, 0.20f), Rgba(accent.r, accent.g, accent.b, 0.34f));
        }
    }
    else
    {
        DrawShadow(cv, body, rad, 3.0f * lift, 10.0f, 0.34f * lift, 0.0f, 0.0f, 0.0f);
        float k = (hovered ? 0.10f : 0.0f) - (pressed ? 0.06f : 0.0f);
        FillGradient(cv, body, rad, Rgba(64, 84, 120, 0.60f + k), Rgba(34, 46, 72, 0.50f + k));
        StrokeGradient(cv, body, rad, 1.0f, -1.0f, Rgba(0, 0, 0, 0.44f), Rgba(0, 0, 0, 0.36f), Rgba(0, 0, 0, 0.44f));
        StrokeGradient(cv, body, rad, 1.0f, 0.0f, Rgba(255, 255, 255, 0.34f), Rgba(255, 255, 255, 0.10f), Rgba(255, 255, 255, 0.22f));
        if (hovered)
        {
            StrokeGradient(cv, body, rad, 1.0f, 1.0f, Rgba(accent.r, accent.g, accent.b, 0.46f),
                           Rgba(accent.r, accent.g, accent.b, 0.22f), Rgba(accent.r, accent.g, accent.b, 0.36f));
        }
    }
}

inline void DrawGlassCheckbox(DibCanvas& cv, const RectF& box, bool light, bool checked, bool hovered,
                              bool disabled, const Color& accent)
{
    float rad = (box.x1 - box.x0) * 0.30f;
    if (checked)
    {
        Color top = Rgba((std::min)(255.0f, accent.r + 42.0f), (std::min)(255.0f, accent.g + 42.0f), (std::min)(255.0f, accent.b + 42.0f), disabled ? 0.45f : 0.98f);
        Color bot = Rgba(accent.r * 0.92f, accent.g * 0.92f, accent.b * 0.92f, disabled ? 0.45f : 0.98f);
        DrawShadow(cv, box, rad, 1.5f, 5.0f, disabled ? 0.0f : 0.22f, accent.r * 0.55f, accent.g * 0.55f, accent.b * 0.55f);
        FillGradient(cv, box, rad, top, bot);
        StrokeGradient(cv, box, rad, 1.0f, 0.0f, Rgba(255, 255, 255, 0.85f), Rgba(255, 255, 255, 0.20f), Rgba(255, 255, 255, 0.40f));
        float bw = box.x1 - box.x0;
        float bh = box.y1 - box.y0;
        Color mark = Rgba(255, 255, 255, disabled ? 0.7f : 1.0f);
        float sw = (std::max)(1.8f, bw * 0.13f);
        DrawAALine(cv, box.x0 + bw * 0.26f, box.y0 + bh * 0.53f, box.x0 + bw * 0.43f, box.y0 + bh * 0.70f, sw, mark);
        DrawAALine(cv, box.x0 + bw * 0.43f, box.y0 + bh * 0.70f, box.x0 + bw * 0.76f, box.y0 + bh * 0.31f, sw, mark);
    }
    else
    {
        DrawGlassInset(cv, box, rad, light);
        if (hovered && !disabled)
        {
            StrokeGradient(cv, box, rad, 1.0f, 0.0f, Rgba(accent.r, accent.g, accent.b, 0.80f),
                           Rgba(accent.r, accent.g, accent.b, 0.60f), Rgba(accent.r, accent.g, accent.b, 0.80f));
        }
    }
}

// Horizontal slider: recessed track, accent fill up to the knob, white glass knob with soft shadow.
inline void DrawGlassSlider(DibCanvas& cv, const RectF& track, float knobCx, float knobCy, float knobR,
                            bool light, bool hovered, const Color& accent)
{
    float rad = (track.y1 - track.y0) * 0.5f;
    DrawGlassInset(cv, track, rad, light);
    if (knobCx > track.x0 + 1.0f)
    {
        RectF fill{ track.x0 + 0.5f, track.y0 + 0.5f, (std::min)(track.x1 - 0.5f, knobCx), track.y1 - 0.5f };
        FillGradient(cv, fill, (std::max)(0.0f, rad - 0.5f),
                     Rgba((std::min)(255.0f, accent.r + 40.0f), (std::min)(255.0f, accent.g + 40.0f), (std::min)(255.0f, accent.b + 40.0f), 0.96f),
                     Rgba(accent.r, accent.g, accent.b, 0.96f));
    }
    RectF knob{ knobCx - knobR, knobCy - knobR, knobCx + knobR, knobCy + knobR };
    DrawShadow(cv, knob, knobR, 2.0f, 7.0f, light ? 0.30f : 0.50f, light ? 30.0f : 0.0f, light ? 41.0f : 0.0f, light ? 59.0f : 0.0f);
    if (light)
    {
        FillCircle(cv, knobCx, knobCy, knobR, Rgba(255, 255, 255, 1.0f), Rgba(232, 240, 250, 1.0f));
        StrokeGradient(cv, knob, knobR, 1.0f, 0.0f, Rgba(255, 255, 255, 1.0f), Rgba(255, 255, 255, 0.6f), Rgba(160, 180, 205, 0.55f));
    }
    else
    {
        FillCircle(cv, knobCx, knobCy, knobR, Rgba(238, 244, 252, 1.0f), Rgba(176, 192, 214, 1.0f));
        StrokeGradient(cv, knob, knobR, 1.0f, 0.0f, Rgba(255, 255, 255, 1.0f), Rgba(255, 255, 255, 0.5f), Rgba(120, 140, 170, 0.6f));
    }
    float dotR = knobR * (hovered ? 0.40f : 0.32f);
    FillCircle(cv, knobCx, knobCy, dotR, Rgba(accent.r, accent.g, accent.b, 1.0f), Rgba(accent.r * 0.82f, accent.g * 0.82f, accent.b * 0.82f, 1.0f));
}

// Translucent tinted pill/badge (status chips, version badge).
inline void DrawTintPill(DibCanvas& cv, const RectF& rc, const Color& tint, bool light)
{
    float rad = (rc.y1 - rc.y0) * 0.5f;
    FillGradient(cv, rc, rad, Rgba(tint.r, tint.g, tint.b, light ? 0.20f : 0.24f), Rgba(tint.r, tint.g, tint.b, light ? 0.12f : 0.14f));
    StrokeGradient(cv, rc, rad, 1.0f, 0.0f, Rgba(255, 255, 255, light ? 0.80f : 0.24f),
                   Rgba(tint.r, tint.g, tint.b, 0.40f), Rgba(tint.r, tint.g, tint.b, 0.55f));
}

// ---------------------------------------------------------------------------------------------
// Backdrop: blurred desktop wallpaper + soft aurora, rendered under every glass surface.
// ---------------------------------------------------------------------------------------------
class Backdrop
{
public:
    void Invalidate() { valid_ = false; }

    void Render(DibCanvas& dst, bool light)
    {
        if (!dst.px || dst.w <= 0 || dst.h <= 0) return;
        EnsureBuilt();

        float mix = light ? Lerp(0.34f, 0.70f, 1.0f - avgLuma_) : Lerp(0.50f, 0.82f, avgLuma_);
        Color amb = light ? Rgba(242, 246, 252, mix) : Rgba(9, 14, 26, mix);

        for (int y = 0; y < dst.h; ++y)
        {
            uint32_t* row = dst.px + static_cast<size_t>(y) * static_cast<size_t>(dst.w);
            float fy = (static_cast<float>(y) + 0.5f) / static_cast<float>(dst.h) * static_cast<float>(sh_) - 0.5f;
            int y0 = std::clamp(static_cast<int>(std::floor(fy)), 0, sh_ - 1);
            int y1 = (std::min)(y0 + 1, sh_ - 1);
            float ty = Clamp01(fy - static_cast<float>(y0));
            for (int x = 0; x < dst.w; ++x)
            {
                float fx = (static_cast<float>(x) + 0.5f) / static_cast<float>(dst.w) * static_cast<float>(sw_) - 0.5f;
                int x0 = std::clamp(static_cast<int>(std::floor(fx)), 0, sw_ - 1);
                int x1 = (std::min)(x0 + 1, sw_ - 1);
                float tx = Clamp01(fx - static_cast<float>(x0));

                float rgb[3];
                for (int c = 0; c < 3; ++c)
                {
                    float a = data_[(static_cast<size_t>(y0) * sw_ + x0) * 3 + c];
                    float b = data_[(static_cast<size_t>(y0) * sw_ + x1) * 3 + c];
                    float cc = data_[(static_cast<size_t>(y1) * sw_ + x0) * 3 + c];
                    float d = data_[(static_cast<size_t>(y1) * sw_ + x1) * 3 + c];
                    rgb[c] = Lerp(Lerp(a, b, tx), Lerp(cc, d, tx), ty);
                }
                float r = Lerp(rgb[0], amb.r, amb.a);
                float g = Lerp(rgb[1], amb.g, amb.a);
                float b = Lerp(rgb[2], amb.b, amb.a);
                row[x] = 0xFF000000u |
                         (static_cast<uint32_t>(std::clamp(r, 0.0f, 255.0f)) << 16) |
                         (static_cast<uint32_t>(std::clamp(g, 0.0f, 255.0f)) << 8) |
                         static_cast<uint32_t>(std::clamp(b, 0.0f, 255.0f));
            }
        }
    }

private:
    std::vector<float> data_;
    int sw_ = 0;
    int sh_ = 0;
    float avgLuma_ = 0.5f;
    bool valid_ = false;

    static bool WallpaperPath(std::wstring& out)
    {
        wchar_t buf[1024]{};
        if (SystemParametersInfoW(SPI_GETDESKWALLPAPER, static_cast<UINT>(ARRAYSIZE(buf)), buf, 0) && buf[0] != L'\0' &&
            GetFileAttributesW(buf) != INVALID_FILE_ATTRIBUTES)
        {
            out = buf;
            return true;
        }
        wchar_t appData[1024]{};
        DWORD n = GetEnvironmentVariableW(L"APPDATA", appData, static_cast<DWORD>(ARRAYSIZE(appData)));
        if (n > 0 && n < ARRAYSIZE(appData))
        {
            std::wstring p = std::wstring(appData, n) + L"\\Microsoft\\Windows\\Themes\\TranscodedWallpaper";
            if (GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES)
            {
                out = p;
                return true;
            }
        }
        return false;
    }

    bool LoadWallpaper(int tw, int th, std::vector<float>& out)
    {
        std::wstring path;
        if (!WallpaperPath(path)) return false;

        HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        bool ok = false;
        {
            Microsoft::WRL::ComPtr<IWICImagingFactory> wic;
            if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))))
            {
                Microsoft::WRL::ComPtr<IWICBitmapDecoder> dec;
                Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;
                Microsoft::WRL::ComPtr<IWICBitmapScaler> scaler;
                Microsoft::WRL::ComPtr<IWICFormatConverter> conv;
                if (SUCCEEDED(wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec)) &&
                    SUCCEEDED(dec->GetFrame(0, &frame)) &&
                    SUCCEEDED(wic->CreateBitmapScaler(&scaler)) &&
                    SUCCEEDED(scaler->Initialize(frame.Get(), static_cast<UINT>(tw), static_cast<UINT>(th), WICBitmapInterpolationModeFant)) &&
                    SUCCEEDED(wic->CreateFormatConverter(&conv)) &&
                    SUCCEEDED(conv->Initialize(scaler.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)))
                {
                    std::vector<uint8_t> raw(static_cast<size_t>(tw) * static_cast<size_t>(th) * 4u);
                    if (SUCCEEDED(conv->CopyPixels(nullptr, static_cast<UINT>(tw * 4), static_cast<UINT>(raw.size()), raw.data())))
                    {
                        out.resize(static_cast<size_t>(tw) * static_cast<size_t>(th) * 3u);
                        for (size_t i = 0; i < static_cast<size_t>(tw) * static_cast<size_t>(th); ++i)
                        {
                            out[i * 3 + 0] = static_cast<float>(raw[i * 4 + 2]);
                            out[i * 3 + 1] = static_cast<float>(raw[i * 4 + 1]);
                            out[i * 3 + 2] = static_cast<float>(raw[i * 4 + 0]);
                        }
                        ok = true;
                    }
                }
            }
        }
        if (SUCCEEDED(comHr)) CoUninitialize();
        return ok;
    }

    static void BoxBlurPass(std::vector<float>& buf, int w, int h, int radius)
    {
        std::vector<float> tmp(buf.size());
        float inv = 1.0f / static_cast<float>(radius * 2 + 1);
        for (int y = 0; y < h; ++y)
        {
            for (int c = 0; c < 3; ++c)
            {
                float sum = 0.0f;
                for (int k = -radius; k <= radius; ++k)
                    sum += buf[(static_cast<size_t>(y) * w + std::clamp(k, 0, w - 1)) * 3 + c];
                for (int x = 0; x < w; ++x)
                {
                    tmp[(static_cast<size_t>(y) * w + x) * 3 + c] = sum * inv;
                    int addX = std::clamp(x + radius + 1, 0, w - 1);
                    int subX = std::clamp(x - radius, 0, w - 1);
                    sum += buf[(static_cast<size_t>(y) * w + addX) * 3 + c] - buf[(static_cast<size_t>(y) * w + subX) * 3 + c];
                }
            }
        }
        for (int x = 0; x < w; ++x)
        {
            for (int c = 0; c < 3; ++c)
            {
                float sum = 0.0f;
                for (int k = -radius; k <= radius; ++k)
                    sum += tmp[(static_cast<size_t>(std::clamp(k, 0, h - 1)) * w + x) * 3 + c];
                for (int y = 0; y < h; ++y)
                {
                    buf[(static_cast<size_t>(y) * w + x) * 3 + c] = sum * inv;
                    int addY = std::clamp(y + radius + 1, 0, h - 1);
                    int subY = std::clamp(y - radius, 0, h - 1);
                    sum += tmp[(static_cast<size_t>(addY) * w + x) * 3 + c] - tmp[(static_cast<size_t>(subY) * w + x) * 3 + c];
                }
            }
        }
    }

    static void AddOrb(std::vector<float>& buf, int w, int h, float cx, float cy, float rad, float r, float g, float b, float alpha)
    {
        for (int y = 0; y < h; ++y)
        {
            for (int x = 0; x < w; ++x)
            {
                float dx = (static_cast<float>(x) / static_cast<float>(w) - cx);
                float dy = (static_cast<float>(y) / static_cast<float>(h) - cy) * (static_cast<float>(h) / static_cast<float>(w));
                float d = std::sqrt(dx * dx + dy * dy) / rad;
                float a = alpha * (1.0f - Smooth(0.0f, 1.0f, d));
                size_t i = (static_cast<size_t>(y) * w + x) * 3;
                buf[i + 0] = Lerp(buf[i + 0], r, a);
                buf[i + 1] = Lerp(buf[i + 1], g, a);
                buf[i + 2] = Lerp(buf[i + 2], b, a);
            }
        }
    }

    void EnsureBuilt()
    {
        if (valid_ && !data_.empty()) return;
        sw_ = 160;
        sh_ = 100;
        std::vector<float> img;
        if (!LoadWallpaper(sw_, sh_, img))
        {
            img.assign(static_cast<size_t>(sw_) * static_cast<size_t>(sh_) * 3u, 0.0f);
            for (int y = 0; y < sh_; ++y)
            {
                for (int x = 0; x < sw_; ++x)
                {
                    float tx = static_cast<float>(x) / static_cast<float>(sw_ - 1);
                    float ty = static_cast<float>(y) / static_cast<float>(sh_ - 1);
                    size_t i = (static_cast<size_t>(y) * sw_ + x) * 3;
                    img[i + 0] = 70.0f + 120.0f * tx * (1.0f - ty * 0.4f);
                    img[i + 1] = 130.0f + 70.0f * (1.0f - tx) * (1.0f - ty * 0.5f);
                    img[i + 2] = 210.0f - 40.0f * ty + 20.0f * (1.0f - tx);
                }
            }
        }
        for (int pass = 0; pass < 3; ++pass) BoxBlurPass(img, sw_, sh_, 6);

        // Vibrancy
        for (size_t i = 0; i + 2 < img.size(); i += 3)
        {
            float l = 0.2126f * img[i] + 0.7152f * img[i + 1] + 0.0722f * img[i + 2];
            for (int c = 0; c < 3; ++c) img[i + c] = std::clamp(l + (img[i + c] - l) * 1.18f, 0.0f, 255.0f);
        }

        // Soft aurora orbs keep the glass lively even over flat wallpapers.
        AddOrb(img, sw_, sh_, 0.12f, 0.05f, 0.55f, 120.0f, 190.0f, 255.0f, 0.34f);
        AddOrb(img, sw_, sh_, 0.92f, 0.18f, 0.50f, 196.0f, 168.0f, 255.0f, 0.30f);
        AddOrb(img, sw_, sh_, 0.52f, 1.02f, 0.62f, 140.0f, 232.0f, 214.0f, 0.26f);

        double sum = 0.0;
        size_t n = img.size() / 3;
        for (size_t i = 0; i < n; ++i)
            sum += 0.2126 * img[i * 3] + 0.7152 * img[i * 3 + 1] + 0.0722 * img[i * 3 + 2];
        avgLuma_ = n ? static_cast<float>(sum / static_cast<double>(n) / 255.0) : 0.5f;
        data_ = std::move(img);
        valid_ = true;
    }
};

inline bool SystemUsesLightTheme()
{
    DWORD val = 1;
    DWORD sz = sizeof(val);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &val, &sz) == ERROR_SUCCESS)
    {
        return val != 0;
    }
    return true;
}
} // namespace glassui
