#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dwmapi.h>

namespace tw
{
using FnDwmpCreateSharedThumbnailVisual = HRESULT(WINAPI*)(
    HWND hwndDestination,
    HWND hwndSource,
    DWORD dwThumbnailFlags,
    DWM_THUMBNAIL_PROPERTIES* pThumbnailProperties,
    void* pDCompDevice,
    void** ppVisual,
    HTHUMBNAIL* phThumbnailId);

using FnDwmpQueryWindowThumbnailSourceSize = HRESULT(WINAPI*)(
    HWND hwndSource,
    BOOL fSourceClientAreaOnly,
    SIZE* pSize);

struct DwmPrivateApi
{
    FnDwmpCreateSharedThumbnailVisual createSharedThumbnailVisual = nullptr;
    FnDwmpQueryWindowThumbnailSourceSize queryThumbnailSourceSize = nullptr;

    bool Load()
    {
        if (createSharedThumbnailVisual && queryThumbnailSourceSize) return true;
        HMODULE hDwm = GetModuleHandleW(L"dwmapi.dll");
        if (!hDwm) hDwm = LoadLibraryW(L"dwmapi.dll");
        if (!hDwm) return false;

        createSharedThumbnailVisual = reinterpret_cast<FnDwmpCreateSharedThumbnailVisual>(
            GetProcAddress(hDwm, MAKEINTRESOURCEA(147)));
        queryThumbnailSourceSize = reinterpret_cast<FnDwmpQueryWindowThumbnailSourceSize>(
            GetProcAddress(hDwm, MAKEINTRESOURCEA(162)));

        return createSharedThumbnailVisual != nullptr;
    }

    bool Ready() const
    {
        return createSharedThumbnailVisual != nullptr;
    }
};
} // namespace tw
