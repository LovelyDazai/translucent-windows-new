#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <objbase.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../src/common.h"
#include "../src/config.h"
#include "../src/window_manager.h"

namespace
{
constexpr const wchar_t* kChildClassDark = L"TWNew_VerifyChildDark";
constexpr const wchar_t* kChildClassLight = L"TWNew_VerifyChildLight";
constexpr const wchar_t* kChildClassTopmost = L"TWNew_VerifyChildTopmost";
constexpr const wchar_t* kChildClassStar = L"TWNew_VerifyChildStar";
constexpr const wchar_t* kPopupClass = L"TWNew_VerifyOwnedPopup";
constexpr UINT kMsgToggleOwnedPopup = WM_USER + 20;
constexpr UINT kMsgSetLightMode = WM_USER + 21;

struct ChildMode
{
    int kind = 0; // 0 = dark, 1 = light, 2 = topmost, 3 = starfield
    HWND ownedPopup = nullptr;
};
ChildMode g_mode;

LRESULT CALLBACK OwnedPopupProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (msg == WM_PAINT)
    {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        if (hdc)
        {
            RECT rc{};
            GetClientRect(hwnd, &rc);
            HBRUSH br = CreateSolidBrush(RGB(48, 52, 64));
            FillRect(hdc, &rc, br);
            DeleteObject(br);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK VerifyChildProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (msg == kMsgSetLightMode)
    {
        g_mode.kind = (wParam != 0) ? 1 : 0;
        InvalidateRect(hwnd, nullptr, TRUE);
        UpdateWindow(hwnd);
        return 1;
    }
    if (msg == kMsgToggleOwnedPopup)
    {
        if (wParam != 0)
        {
            if (!g_mode.ownedPopup)
            {
                WNDCLASSEXW pwc{};
                pwc.cbSize = sizeof(pwc);
                pwc.lpfnWndProc = OwnedPopupProc;
                pwc.hInstance = GetModuleHandleW(nullptr);
                pwc.lpszClassName = kPopupClass;
                RegisterClassExW(&pwc);

                RECT wr{};
                GetWindowRect(hwnd, &wr);
                g_mode.ownedPopup = CreateWindowExW(
                    0, kPopupClass, L"",
                    WS_POPUP | WS_VISIBLE,
                    wr.right - 340, wr.top + 48, 300, 320,
                    hwnd, nullptr, GetModuleHandleW(nullptr), nullptr);
                ShowWindow(g_mode.ownedPopup, SW_SHOWNOACTIVATE);
                UpdateWindow(g_mode.ownedPopup);
            }
            return reinterpret_cast<LRESULT>(g_mode.ownedPopup);
        }
        else
        {
            if (g_mode.ownedPopup)
            {
                DestroyWindow(g_mode.ownedPopup);
                g_mode.ownedPopup = nullptr;
            }
            return 0;
        }
    }
    if (msg == WM_PAINT)
    {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        if (hdc)
        {
            RECT rc{};
            GetClientRect(hwnd, &rc);
            if (g_mode.kind == 1)
            {
                // Realistic Light Mode app layout: #F3F3F3 sidebar + #FFFFFF editor + dark/muted text + button
                HBRUSH br = CreateSolidBrush(RGB(255, 255, 255));
                FillRect(hdc, &rc, br);
                DeleteObject(br);

                int sbW = (std::min)(104L, (rc.right - rc.left) / 3);
                RECT sbRc{ rc.left, rc.top, rc.left + sbW, rc.bottom };
                HBRUSH sbBr = CreateSolidBrush(RGB(243, 243, 243));
                FillRect(hdc, &sbRc, sbBr);
                DeleteObject(sbBr);

                HBRUSH divBr = CreateSolidBrush(RGB(228, 232, 238));
                RECT divRc{ sbRc.right, rc.top, sbRc.right + 1, rc.bottom };
                FillRect(hdc, &divRc, divBr);
                DeleteObject(divBr);

                // Solid black box at (16, 16, 64, 64) for automated contrast sampling
                HBRUSH blk = CreateSolidBrush(RGB(0, 0, 0));
                RECT blkRc{ 16, 16, 64, 64 };
                FillRect(hdc, &blkRc, blk);
                DeleteObject(blk);

                SetBkMode(hdc, TRANSPARENT);
                SetTextColor(hdc, RGB(20, 24, 31));
                RECT titleRc{ sbRc.right + 16, 18, rc.right - 16, 44 };
                DrawTextW(hdc, L"iOS Liquid Glass Light Mode", -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

                SetTextColor(hdc, RGB(110, 119, 129));
                RECT subRc{ sbRc.right + 16, 48, rc.right - 16, 76 };
                DrawTextW(hdc, L"Secondary muted caption #6E7781", -1, &subRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

                RECT sbItemRc{ 16, 76, sbW - 12, 104 };
                SetTextColor(hdc, RGB(36, 41, 47));
                DrawTextW(hdc, L"Sidebar Nav", -1, &sbItemRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

                RECT btnRc{ sbRc.right + 16, 86, sbRc.right + 126, 116 };
                HBRUSH btnBr = CreateSolidBrush(RGB(0, 122, 255));
                FillRect(hdc, &btnRc, btnBr);
                DeleteObject(btnBr);
                SetTextColor(hdc, RGB(255, 255, 255));
                DrawTextW(hdc, L"Primary Action", -1, &btnRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
            else if (g_mode.kind == 2)
            {
                HBRUSH br = CreateSolidBrush(RGB(40, 40, 48));
                FillRect(hdc, &rc, br);
                DeleteObject(br);
            }
            else if (g_mode.kind == 3)
            {
                HBRUSH br = CreateSolidBrush(RGB(0, 0, 0));
                FillRect(hdc, &rc, br);
                DeleteObject(br);
                // Sparse dark stars + dim space text simulating dark Wallpaper Engine scene
                HBRUSH starBr = CreateSolidBrush(RGB(48, 56, 72));
                for (int sy = 24; sy < rc.bottom - 20; sy += 29)
                {
                    for (int sx = 24; sx < rc.right - 20; sx += 31)
                    {
                        RECT sr{ sx, sy, sx + 4, sy + 4 };
                        FillRect(hdc, &sr, starBr);
                    }
                }
                DeleteObject(starBr);
                SetBkMode(hdc, TRANSPARENT);
                SetTextColor(hdc, RGB(70, 74, 82));
                DrawTextW(hdc, L"Day 24354 Space Wallpaper", -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
            else
            {
                HBRUSH br = CreateSolidBrush(RGB(30, 30, 30));
                FillRect(hdc, &rc, br);
                DeleteObject(br);
                SetBkMode(hdc, TRANSPARENT);
                SetTextColor(hdc, RGB(255, 255, 255));
                DrawTextW(hdc, L"Dark Acrylic Test Window", -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    if (msg == WM_DESTROY)
    {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int RunChild(const wchar_t* evName, const wchar_t* kindStr)
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (wcscmp(kindStr, L"light") == 0) g_mode.kind = 1;
    else if (wcscmp(kindStr, L"topmost") == 0) g_mode.kind = 2;
    else if (wcscmp(kindStr, L"star") == 0) g_mode.kind = 3;
    else g_mode.kind = 0;

    const wchar_t* cls = (g_mode.kind == 1) ? kChildClassLight
                       : (g_mode.kind == 2) ? kChildClassTopmost
                       : (g_mode.kind == 3) ? kChildClassStar
                                            : kChildClassDark;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = VerifyChildProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = cls;
    RegisterClassExW(&wc);

    DWORD exStyle = (g_mode.kind == 2) ? WS_EX_TOPMOST : 0;
    int x = (g_mode.kind == 1) ? 260 : (g_mode.kind == 2 ? 420 : 80);
    int y = (g_mode.kind == 1) ? 140 : (g_mode.kind == 2 ? 180 : 80);
    int w = (g_mode.kind == 2) ? 240 : 500;
    int h = (g_mode.kind == 2) ? 180 : 360;

    HWND hwnd = CreateWindowExW(
        exStyle, cls, L"VerifyChildWindow",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        x, y, w, h, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!hwnd) return 2;

    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    HANDLE ev = OpenEventW(EVENT_MODIFY_STATE, FALSE, evName);
    if (ev)
    {
        SetEvent(ev);
        CloseHandle(ev);
    }

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}

void PumpMessagesMs(int ms, tw::WindowManager* mgr = nullptr)
{
    DWORD end = GetTickCount() + static_cast<DWORD>(ms);
    while (static_cast<LONG>(GetTickCount() - end) < 0)
    {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (mgr) mgr->FrameTick();
        Sleep(16);
    }
}

struct SpawnedChild
{
    PROCESS_INFORMATION pi{};
    HWND hwnd = nullptr;
};

bool SpawnChild(const wchar_t* exePath, const wchar_t* binDir, const wchar_t* kind, const wchar_t* clsName, SpawnedChild& out)
{
    wchar_t evName[96]{};
    static int seq = 0;
    swprintf_s(evName, L"Local\\TWNewPaneVerify_%lu_%d", GetCurrentProcessId(), ++seq);
    HANDLE hReady = CreateEventW(nullptr, TRUE, FALSE, evName);

    wchar_t cmd[1200]{};
    swprintf_s(cmd, L"\"%ls\" --child \"%ls\" %ls", exePath, evName, kind);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    if (!CreateProcessW(nullptr, cmd, nullptr, nullptr, FALSE, 0, nullptr, binDir, &si, &out.pi))
    {
        CloseHandle(hReady);
        return false;
    }
    WaitForSingleObject(hReady, 5000);
    CloseHandle(hReady);

    struct Find { DWORD pid; const wchar_t* cls; HWND hwnd; } ctx{ out.pi.dwProcessId, clsName, nullptr };
    for (int i = 0; i < 60 && !ctx.hwnd; ++i)
    {
        EnumWindows([](HWND h, LPARAM lp) -> BOOL {
            auto* f = reinterpret_cast<Find*>(lp);
            DWORD p = 0;
            GetWindowThreadProcessId(h, &p);
            if (p == f->pid && IsWindowVisible(h))
            {
                wchar_t buf[64]{};
                GetClassNameW(h, buf, ARRAYSIZE(buf));
                if (wcscmp(buf, f->cls) == 0)
                {
                    f->hwnd = h;
                    return FALSE;
                }
            }
            return TRUE;
        }, reinterpret_cast<LPARAM>(&ctx));
        if (!ctx.hwnd) Sleep(25);
    }
    out.hwnd = ctx.hwnd;
    return out.hwnd != nullptr;
}

void CloseChild(SpawnedChild& c)
{
    if (c.hwnd && IsWindow(c.hwnd)) PostMessageW(c.hwnd, WM_CLOSE, 0, 0);
    if (c.pi.hProcess)
    {
        if (WaitForSingleObject(c.pi.hProcess, 2000) == WAIT_TIMEOUT) TerminateProcess(c.pi.hProcess, 0);
        CloseHandle(c.pi.hProcess);
        CloseHandle(c.pi.hThread);
    }
    c = {};
}

bool RectNear(const RECT& a, const RECT& b, int tol = 1)
{
    return std::abs(a.left - b.left) <= tol &&
           std::abs(a.top - b.top) <= tol &&
           std::abs(a.right - b.right) <= tol &&
           std::abs(a.bottom - b.bottom) <= tol;
}

void DumpZOrderAround(const char* label, HWND target, HWND pane)
{
    HWND fg = GetForegroundWindow();
    std::printf("  [ZDump %s] fg=0x%llX target=0x%llX pane=0x%llX\n",
                label,
                static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(fg)),
                static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(target)),
                static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(pane)));
    int idx = 0;
    for (HWND cur = GetTopWindow(nullptr); cur && idx < 25; cur = GetWindow(cur, GW_HWNDNEXT), ++idx)
    {
        wchar_t cls[64]{};
        GetClassNameW(cur, cls, ARRAYSIZE(cls));
        LONG_PTR ex = GetWindowLongPtrW(cur, GWL_EXSTYLE);
        RECT rc{};
        GetWindowRect(cur, &rc);
        std::printf("    #%02d 0x%llX [%ls] vis=%d top=%d tool=%d trans=%d (%ld,%ld,%ldx%ld)%s%s\n",
                    idx,
                    static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(cur)),
                    cls,
                    IsWindowVisible(cur) ? 1 : 0,
                    (ex & WS_EX_TOPMOST) ? 1 : 0,
                    (ex & WS_EX_TOOLWINDOW) ? 1 : 0,
                    (ex & WS_EX_TRANSPARENT) ? 1 : 0,
                    rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top,
                    (cur == target) ? " <-- TARGET" : "",
                    (cur == pane) ? " <-- PANE" : "");
    }
}

bool SaveBgraToPng(const uint32_t* bgraTopDown, int w, int h, const std::wstring& path)
{
    if (!bgraTopDown || w <= 0 || h <= 0 || path.empty()) return false;
    using Microsoft::WRL::ComPtr;
    ComPtr<IWICImagingFactory> wic;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) return false;
    ComPtr<IWICStream> stream;
    if (FAILED(wic->CreateStream(&stream))) return false;
    if (FAILED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE))) return false;
    ComPtr<IWICBitmapEncoder> enc;
    if (FAILED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc))) return false;
    if (FAILED(enc->Initialize(stream.Get(), WICBitmapEncoderNoCache))) return false;
    ComPtr<IWICBitmapFrameEncode> frame;
    if (FAILED(enc->CreateNewFrame(&frame, nullptr))) return false;
    if (FAILED(frame->Initialize(nullptr))) return false;
    if (FAILED(frame->SetSize(static_cast<UINT>(w), static_cast<UINT>(h)))) return false;
    WICPixelFormatGUID pf = GUID_WICPixelFormat32bppBGRA;
    if (FAILED(frame->SetPixelFormat(&pf))) return false;
    UINT stride = static_cast<UINT>(w * 4);
    UINT total = stride * static_cast<UINT>(h);
    std::vector<uint8_t> opaque(total);
    for (int i = 0; i < w * h; ++i)
    {
        uint32_t c = bgraTopDown[i];
        opaque[i * 4 + 0] = static_cast<uint8_t>(c & 0xFF);
        opaque[i * 4 + 1] = static_cast<uint8_t>((c >> 8) & 0xFF);
        opaque[i * 4 + 2] = static_cast<uint8_t>((c >> 16) & 0xFF);
        opaque[i * 4 + 3] = 255;
    }
    if (FAILED(frame->WritePixels(static_cast<UINT>(h), stride, total, opaque.data()))) return false;
    if (FAILED(frame->Commit())) return false;
    return SUCCEEDED(enc->Commit());
}
} // namespace

int wmain(int argc, wchar_t** argv)
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc >= 4 && wcscmp(argv[1], L"--child") == 0)
    {
        return RunChild(argv[2], argv[3]);
    }

    std::wstring savePreviewPath;
    for (int i = 1; i + 1 < argc; ++i)
    {
        if (wcscmp(argv[i], L"--save-preview") == 0)
        {
            savePreviewPath = argv[++i];
        }
    }

    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    tw::Logger::Get().Configure(L"", true, true);

    std::printf("[Verify] Starting Hybrid GPU Pane Verification Suite...\n");

    wchar_t exePath[1024]{};
    GetModuleFileNameW(nullptr, exePath, ARRAYSIZE(exePath));
    std::wstring exeStr(exePath);
    size_t slash = exeStr.find_last_of(L"\\/");
    std::wstring binDir = (slash == std::wstring::npos) ? L"." : exeStr.substr(0, slash);

    tw::AppConfig cfg = tw::AppConfig::Default();
    cfg.mode = tw::GlassMode::Hybrid;
    cfg.wallpaper.source = "static";
    cfg.ignoreFullscreen = false;
    cfg.ignoreClasses.push_back("TWNew_VerifyChildStar");
    // Legacy tests 8/9/10/12 assert the uniform light blend; Test 13 covers light_clear explicitly.
    cfg.keying.lightClear = false;

    tw::WindowManager mgr(cfg);
    if (!mgr.Start())
    {
        std::printf("[FAIL] WindowManager::Start failed\n");
        CoUninitialize();
        return 1;
    }

    int failures = 0;
    auto check = [&](bool cond, const char* name, const char* detail) {
        if (cond) std::printf("[PASS] %s: %s\n", name, detail);
        else { std::printf("[FAIL] %s: %s\n", name, detail); ++failures; }
    };

    SpawnedChild darkChild;
    if (!SpawnChild(exePath, binDir.c_str(), L"dark", kChildClassDark, darkChild))
    {
        std::printf("[FAIL] Failed to spawn dark child\n");
        mgr.Shutdown();
        CoUninitialize();
        return 1;
    }

    PumpMessagesMs(120, &mgr);
    mgr.Sweep();
    PumpMessagesMs(120, &mgr);

    auto st1 = mgr.Stats();
    RECT darkVis = tw::VisibleBounds(darkChild.hwnd);
    RECT initThumbDest = mgr.GetThumbnailDestRect(darkChild.hwnd);
    RECT expectedInitDest{ 0, 0, darkVis.right - darkVis.left, darkVis.bottom - darkVis.top };
    POINT center{ (darkVis.left + darkVis.right) / 2, (darkVis.top + darkVis.bottom) / 2 };
    HWND hit = WindowFromPoint(center);
    HWND hitRoot = hit ? GetAncestor(hit, GA_ROOT) : nullptr;
    char buf[256];
    std::snprintf(buf, sizeof(buf), "dwmShared=%zu, hit=0x%llX, darkHwnd=0x%llX, initDest=%ldx%ld",
                  st1.dwmSharedCount,
                  static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(hitRoot)),
                  static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(darkChild.hwnd)),
                  initThumbDest.right - initThumbDest.left,
                  initThumbDest.bottom - initThumbDest.top);
    check(st1.dwmSharedCount >= 1 &&
          hitRoot == darkChild.hwnd &&
          SUCCEEDED(mgr.GetLastThumbnailHr(darkChild.hwnd)) &&
          RectNear(initThumbDest, expectedInitDest, 1),
          "Test 1 (Click-through, initial dwm_shared full-size attach)", buf);

    // Test 2: Instant Resize Tracking (Bug 1 - both pane HWND & shared thumbnail rcDestination)
    bool resizeAllMatched = true;
    const int steps[3][4] = {
        { 120, 100, 820, 540 },
        { 50,  60,  640, 480 },
        { 180, 140, 720, 400 },
    };
    for (int i = 0; i < 3; ++i)
    {
        SetWindowPos(darkChild.hwnd, nullptr, steps[i][0], steps[i][1], steps[i][2], steps[i][3],
                     SWP_NOZORDER | SWP_NOACTIVATE);
        PumpMessagesMs(100, &mgr);
        RECT targetVis = tw::VisibleBounds(darkChild.hwnd);
        RECT paneRect = mgr.GetPaneRectForTarget(darkChild.hwnd);
        RECT thumbDest = mgr.GetThumbnailDestRect(darkChild.hwnd);
        RECT expectedDest{ 0, 0, targetVis.right - targetVis.left, targetVis.bottom - targetVis.top };
        if (!RectNear(targetVis, paneRect, 1) ||
            !RectNear(thumbDest, expectedDest, 1) ||
            FAILED(mgr.GetLastThumbnailHr(darkChild.hwnd)))
        {
            resizeAllMatched = false;
            std::printf("  resize mismatch step %d: target=(%ld,%ld,%ld,%ld) pane=(%ld,%ld,%ld,%ld) thumbDest=%ldx%ld hr=0x%08lX\n",
                        i, targetVis.left, targetVis.top, targetVis.right, targetVis.bottom,
                        paneRect.left, paneRect.top, paneRect.right, paneRect.bottom,
                        thumbDest.right - thumbDest.left, thumbDest.bottom - thumbDest.top,
                        static_cast<unsigned long>(mgr.GetLastThumbnailHr(darkChild.hwnd)));
        }
    }
    check(resizeAllMatched, "Test 2 (Instant Resize Tracking + Shared Thumbnail Resize - Bug 1)",
          "3/3 resize steps matched pane & rcDestination within +/-1px");

    // Test 3: Z-order Stability under Sibling Reorder + WS_EX_TOPMOST Popup (Bug 2)
    SpawnedChild siblingChild, topmostChild;
    SpawnChild(exePath, binDir.c_str(), L"dark", kChildClassDark, siblingChild);
    SpawnChild(exePath, binDir.c_str(), L"topmost", kChildClassTopmost, topmostChild);
    SetWindowPos(siblingChild.hwnd, nullptr, 300, 180, 460, 320, SWP_NOACTIVATE);
    PumpMessagesMs(120, &mgr);
    mgr.Sweep();
    PumpMessagesMs(120, &mgr);

    for (int i = 0; i < 4; ++i)
    {
        AllowSetForegroundWindow(siblingChild.pi.dwProcessId);
        SetForegroundWindow(siblingChild.hwnd);
        BringWindowToTop(siblingChild.hwnd);
        PumpMessagesMs(48, &mgr);
        AllowSetForegroundWindow(darkChild.pi.dwProcessId);
        SetForegroundWindow(darkChild.hwnd);
        BringWindowToTop(darkChild.hwnd);
        PumpMessagesMs(48, &mgr);
        SetWindowPos(topmostChild.hwnd, HWND_TOPMOST, 420, 180, 240, 180, SWP_NOACTIVATE);
        PumpMessagesMs(64, &mgr);
    }
    mgr.Sweep();
    PumpMessagesMs(64, &mgr);

    auto st3 = mgr.Stats();
    bool zDarkOk = mgr.IsPaneInFrontOfTarget(darkChild.hwnd);
    bool zSibOk = mgr.IsPaneInFrontOfTarget(siblingChild.hwnd);
    bool notBothTopmost = !(mgr.IsPaneTopmost(darkChild.hwnd) && mgr.IsPaneTopmost(siblingChild.hwnd));
    std::snprintf(buf, sizeof(buf), "totalManaged=%zu, zDarkOk=%d, zSibOk=%d, notBothTopmost=%d, unexpectedDetaches=%zu",
                  st3.totalManaged, zDarkOk ? 1 : 0, zSibOk ? 1 : 0, notBothTopmost ? 1 : 0, mgr.UnexpectedDetachCount());
    check(st3.totalManaged >= 2 && zDarkOk && zSibOk && notBothTopmost && mgr.UnexpectedDetachCount() == 0,
          "Test 3 (Z-Order stability across sibling foreground switch & TOPMOST popup - Bug 2)", buf);
    if (!zSibOk) DumpZOrderAround("Test3-sib", siblingChild.hwnd, mgr.GetPaneHwnd(siblingChild.hwnd));

    // Test 4: Light Window Auto-Detection -> dwm_shared(light) GPU Frosted Glass
    SpawnedChild lightChild;
    SpawnChild(exePath, binDir.c_str(), L"light", kChildClassLight, lightChild);
    SetWindowPos(lightChild.hwnd, HWND_TOP, 80, 140, 320, 300, SWP_NOACTIVATE);
    AllowSetForegroundWindow(lightChild.pi.dwProcessId);
    SetForegroundWindow(lightChild.hwnd);
    BringWindowToTop(lightChild.hwnd);
    PumpMessagesMs(120, &mgr);
    mgr.Sweep();
    PumpMessagesMs(120, &mgr);

    auto st4 = mgr.Stats();
    LONG_PTR lightEx = GetWindowLongPtrW(lightChild.hwnd, GWL_EXSTYLE);
    bool lightIsLight = mgr.IsPaneLight(lightChild.hwnd);
    bool lightIsShared = mgr.IsPaneDwmShared(lightChild.hwnd);
    bool lightFrontOk = mgr.IsPaneInFrontOfTarget(lightChild.hwnd);
    RECT lightVis = tw::VisibleBounds(lightChild.hwnd);
    POINT lightCenter{ (lightVis.left + lightVis.right) / 2, (lightVis.top + lightVis.bottom) / 2 };
    HWND lightHit = WindowFromPoint(lightCenter);
    HWND lightHitRoot = lightHit ? GetAncestor(lightHit, GA_ROOT) : nullptr;
    std::snprintf(buf, sizeof(buf), "dwmSharedLight=%zu, isLight=%d, dwmShared=%d, front=%d, layered=%d, hitOk=%d",
                  st4.dwmSharedLightCount,
                  lightIsLight ? 1 : 0,
                  lightIsShared ? 1 : 0,
                  lightFrontOk ? 1 : 0,
                  (lightEx & WS_EX_LAYERED) ? 1 : 0,
                  (lightHitRoot == lightChild.hwnd) ? 1 : 0);
    check(st4.dwmSharedLightCount >= 1 &&
          lightIsLight &&
          lightIsShared &&
          lightFrontOk &&
          (lightEx & WS_EX_LAYERED) == 0 &&
          lightHitRoot == lightChild.hwnd,
          "Test 4 (Auto Light detection -> dwm_shared(light) GPU frosted glass)", buf);
    if (!lightFrontOk) DumpZOrderAround("Test4-light", lightChild.hwnd, mgr.GetPaneHwnd(lightChild.hwnd));

    // Test 10: Real GPU Screen Pixel Readback Proof for iOS Liquid Glass Light Mode
    {
        wchar_t tempDir[MAX_PATH]{};
        GetTempPathW(ARRAYSIZE(tempDir), tempDir);
        std::wstring bmpPath = std::wstring(tempDir) + L"twnew_test_wall.bmp";
        {
            const int bw = 256, bh = 256;
            BITMAPFILEHEADER bfh{};
            BITMAPINFOHEADER bih{};
            bih.biSize = sizeof(bih);
            bih.biWidth = bw;
            bih.biHeight = -bh; // top-down DIB
            bih.biPlanes = 1;
            bih.biBitCount = 24;
            bih.biCompression = BI_RGB;
            DWORD imgBytes = static_cast<DWORD>(bw * bh * 3);
            bfh.bfType = 0x4D42;
            bfh.bfOffBits = sizeof(bfh) + sizeof(bih);
            bfh.bfSize = bfh.bfOffBits + imgBytes;
            std::vector<uint8_t> pixels(imgBytes);
            // Smooth anime-sky gradient: vivid azure top-left -> soft lavender middle -> warm peach-cyan bottom-right,
            // with bright highlight cloud + deep indigo shadow to verify zero ColorMatrix 2x overexposure clipping!
            for (int y = 0; y < bh; ++y)
            {
                double ty = static_cast<double>(y) / (bh - 1);
                for (int x = 0; x < bw; ++x)
                {
                    double tx = static_cast<double>(x) / (bw - 1);
                    int r = static_cast<int>(std::clamp(45.0 + 175.0 * tx + 30.0 * ty, 0.0, 240.0));
                    int g = static_cast<int>(std::clamp(135.0 + 60.0 * (1.0 - ty) + 40.0 * tx, 0.0, 240.0));
                    int b = static_cast<int>(std::clamp(235.0 - 55.0 * ty + 15.0 * (1.0 - tx), 0.0, 248.0));
                    // Bright highlight blob on right side to verify highlight roll-off never blows out to nuclear 255
                    double dx = tx - 0.80, dy = ty - 0.30;
                    double glow = std::exp(-(dx * dx + dy * dy) * 18.0);
                    r = std::min(250, static_cast<int>(r + 95.0 * glow));
                    g = std::min(250, static_cast<int>(g + 75.0 * glow));
                    b = std::min(252, static_cast<int>(b + 30.0 * glow));

                    size_t idx = (static_cast<size_t>(y) * bw + x) * 3;
                    pixels[idx + 0] = static_cast<uint8_t>(b);
                    pixels[idx + 1] = static_cast<uint8_t>(g);
                    pixels[idx + 2] = static_cast<uint8_t>(r);
                }
            }
            FILE* f = nullptr;
            if (_wfopen_s(&f, bmpPath.c_str(), L"wb") == 0 && f)
            {
                std::fwrite(&bfh, 1, sizeof(bfh), f);
                std::fwrite(&bih, 1, sizeof(bih), f);
                std::fwrite(pixels.data(), 1, pixels.size(), f);
                std::fclose(f);
            }
        }

        tw::AppConfig pxCfg = cfg;
        pxCfg.wallpaper.source = "file";
        pxCfg.wallpaper.file = tw::WideToUtf8(bmpPath);
        mgr.ReloadConfig(pxCfg);
        SetWindowPos(lightChild.hwnd, HWND_TOP, 80, 140, 420, 300, SWP_NOACTIVATE);
        PumpMessagesMs(240, &mgr);
        mgr.Sweep();
        PumpMessagesMs(240, &mgr);

        HWND paneHwnd = mgr.GetPaneHwnd(lightChild.hwnd);
        RECT paneRc{};
        if (paneHwnd) GetWindowRect(paneHwnd, &paneRc);
        int pw = (std::max)(1, static_cast<int>(paneRc.right - paneRc.left));
        int ph = (std::max)(1, static_cast<int>(paneRc.bottom - paneRc.top));

        int br = -1, bg = -1, bb = -1;
        int wr = -1, wg = -1, wb = -1;
        int sidR = -1, sidG = -1, sidB = -1;
        int btnR = -1, btnG = -1, btnB = -1;
        bool capOk = false;
        DWORD capErr = 0;

        if (paneHwnd && pw > 80 && ph > 80)
        {
            HDC mdc = CreateCompatibleDC(nullptr);
            BITMAPINFO bmi{};
            bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bmi.bmiHeader.biWidth = pw;
            bmi.bmiHeader.biHeight = -ph;
            bmi.bmiHeader.biPlanes = 1;
            bmi.bmiHeader.biBitCount = 32;
            bmi.bmiHeader.biCompression = BI_RGB;
            void* bits = nullptr;
            HBITMAP bmp = CreateDIBSection(mdc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
            if (mdc && bmp && bits)
            {
                HGDIOBJ old = SelectObject(mdc, bmp);
                if (PrintWindow(paneHwnd, mdc, PW_RENDERFULLCONTENT))
                {
                    GdiFlush();
                    const uint32_t* px = static_cast<const uint32_t*>(bits);
                    if (!savePreviewPath.empty())
                    {
                        SaveBgraToPng(px, pw, ph, savePreviewPath);
                    }

                    POINT ptBlack{ 40, 40 };
                    POINT ptWhite{ 220, 180 };
                    POINT ptSidebar{ 40, 180 };
                    POINT ptBtn{ 124, 92 };
                    ClientToScreen(lightChild.hwnd, &ptBlack);
                    ClientToScreen(lightChild.hwnd, &ptWhite);
                    ClientToScreen(lightChild.hwnd, &ptSidebar);
                    ClientToScreen(lightChild.hwnd, &ptBtn);
                    int bx = std::clamp(static_cast<int>(ptBlack.x - paneRc.left), 0, pw - 1);
                    int by = std::clamp(static_cast<int>(ptBlack.y - paneRc.top), 0, ph - 1);
                    int wx = std::clamp(static_cast<int>(ptWhite.x - paneRc.left), 0, pw - 1);
                    int wy = std::clamp(static_cast<int>(ptWhite.y - paneRc.top), 0, ph - 1);
                    int sx = std::clamp(static_cast<int>(ptSidebar.x - paneRc.left), 0, pw - 1);
                    int sy = std::clamp(static_cast<int>(ptSidebar.y - paneRc.top), 0, ph - 1);
                    int tx = std::clamp(static_cast<int>(ptBtn.x - paneRc.left), 0, pw - 1);
                    int ty = std::clamp(static_cast<int>(ptBtn.y - paneRc.top), 0, ph - 1);

                    uint32_t cb = px[static_cast<size_t>(by) * pw + bx];
                    br = static_cast<int>((cb >> 16) & 0xFF);
                    bg = static_cast<int>((cb >> 8) & 0xFF);
                    bb = static_cast<int>(cb & 0xFF);

                    uint32_t cw = px[static_cast<size_t>(wy) * pw + wx];
                    wr = static_cast<int>((cw >> 16) & 0xFF);
                    wg = static_cast<int>((cw >> 8) & 0xFF);
                    wb = static_cast<int>(cw & 0xFF);

                    uint32_t cside = px[static_cast<size_t>(sy) * pw + sx];
                    sidR = static_cast<int>((cside >> 16) & 0xFF);
                    sidG = static_cast<int>((cside >> 8) & 0xFF);
                    sidB = static_cast<int>(cside & 0xFF);

                    uint32_t cbtn = px[static_cast<size_t>(ty) * pw + tx];
                    btnR = static_cast<int>((cbtn >> 16) & 0xFF);
                    btnG = static_cast<int>((cbtn >> 8) & 0xFF);
                    btnB = static_cast<int>(cbtn & 0xFF);
                    capOk = true;
                }
                else
                {
                    capErr = GetLastError();
                }
                SelectObject(mdc, old);
            }
            if (bmp) DeleteObject(bmp);
            if (mdc) DeleteDC(mdc);
        }

        // ---- Test 12: wallpaper.brightness actually changes the rendered glass ----
        {
            auto sampleLuma = [&](double brightness, int& outR, int& outG, int& outB) -> bool {
                tw::AppConfig bc = pxCfg;
                bc.wallpaper.darkBrightness = brightness;
                bc.wallpaper.lightBrightness = brightness;
                mgr.ReloadConfig(bc);
                PumpMessagesMs(240, &mgr);
                mgr.Sweep();
                PumpMessagesMs(240, &mgr);
                HWND ph2 = mgr.GetPaneHwnd(lightChild.hwnd);
                RECT rc2{};
                if (!ph2 || !GetWindowRect(ph2, &rc2)) return false;
                int w2 = (std::max)(1, static_cast<int>(rc2.right - rc2.left));
                int h2 = (std::max)(1, static_cast<int>(rc2.bottom - rc2.top));
                HDC mdc2 = CreateCompatibleDC(nullptr);
                BITMAPINFO bmi2{};
                bmi2.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
                bmi2.bmiHeader.biWidth = w2;
                bmi2.bmiHeader.biHeight = -h2;
                bmi2.bmiHeader.biPlanes = 1;
                bmi2.bmiHeader.biBitCount = 32;
                bmi2.bmiHeader.biCompression = BI_RGB;
                void* bits2 = nullptr;
                HBITMAP bmp2 = CreateDIBSection(mdc2, &bmi2, DIB_RGB_COLORS, &bits2, nullptr, 0);
                bool ok2 = false;
                if (mdc2 && bmp2 && bits2)
                {
                    HGDIOBJ old2 = SelectObject(mdc2, bmp2);
                    if (PrintWindow(ph2, mdc2, PW_RENDERFULLCONTENT))
                    {
                        GdiFlush();
                        POINT pt{ 220, 180 };
                        ClientToScreen(lightChild.hwnd, &pt);
                        int sx2 = std::clamp(static_cast<int>(pt.x - rc2.left), 0, w2 - 1);
                        int sy2 = std::clamp(static_cast<int>(pt.y - rc2.top), 0, h2 - 1);
                        uint32_t c = static_cast<const uint32_t*>(bits2)[static_cast<size_t>(sy2) * w2 + sx2];
                        outR = static_cast<int>((c >> 16) & 0xFF);
                        outG = static_cast<int>((c >> 8) & 0xFF);
                        outB = static_cast<int>(c & 0xFF);
                        ok2 = true;
                    }
                    SelectObject(mdc2, old2);
                }
                if (bmp2) DeleteObject(bmp2);
                if (mdc2) DeleteDC(mdc2);
                return ok2;
            };

            int dR = -1, dG = -1, dB = -1, nR = -1, nG = -1, nB = -1, hR = -1, hG = -1, hB = -1;
            bool okDim = sampleLuma(0.50, dR, dG, dB);
            bool okNorm = sampleLuma(1.00, nR, nG, nB);
            bool okHigh = sampleLuma(1.60, hR, hG, hB);
            int lumDim = dR * 3 + dG * 6 + dB;
            int lumNorm = nR * 3 + nG * 6 + nB;
            int lumHigh = hR * 3 + hG * 6 + hB;
            bool brightOk = okDim && okNorm && okHigh &&
                            lumDim + 50 < lumNorm && lumNorm + 50 < lumHigh;
            std::snprintf(buf, sizeof(buf),
                          "50%%=(%d,%d,%d) 100%%=(%d,%d,%d) 160%%=(%d,%d,%d) luma10x: %d < %d < %d",
                          dR, dG, dB, nR, nG, nB, hR, hG, hB, lumDim / 10, lumNorm / 10, lumHigh / 10);
            check(brightOk, "Test 12 (wallpaper.brightness dims/brightens rendered glass monotonically)", buf);
        }

        // ---- Test 13: light_clear keys light windows like dark mode (white bg see-through, text solid) ----
        {
            auto capture3 = [&](const tw::AppConfig& c, const POINT (&clientPts)[3], int (&rgb)[3][3]) -> bool {
                mgr.ReloadConfig(c);
                PumpMessagesMs(240, &mgr);
                mgr.Sweep();
                PumpMessagesMs(240, &mgr);
                HWND ph3 = mgr.GetPaneHwnd(lightChild.hwnd);
                RECT rc3{};
                if (!ph3 || !GetWindowRect(ph3, &rc3)) return false;
                int w3 = (std::max)(1, static_cast<int>(rc3.right - rc3.left));
                int h3 = (std::max)(1, static_cast<int>(rc3.bottom - rc3.top));
                HDC mdc3 = CreateCompatibleDC(nullptr);
                BITMAPINFO bmi3{};
                bmi3.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
                bmi3.bmiHeader.biWidth = w3;
                bmi3.bmiHeader.biHeight = -h3;
                bmi3.bmiHeader.biPlanes = 1;
                bmi3.bmiHeader.biBitCount = 32;
                bmi3.bmiHeader.biCompression = BI_RGB;
                void* bits3 = nullptr;
                HBITMAP bmp3 = CreateDIBSection(mdc3, &bmi3, DIB_RGB_COLORS, &bits3, nullptr, 0);
                bool ok3 = false;
                if (mdc3 && bmp3 && bits3)
                {
                    HGDIOBJ old3 = SelectObject(mdc3, bmp3);
                    if (PrintWindow(ph3, mdc3, PW_RENDERFULLCONTENT))
                    {
                        GdiFlush();
                        if (!savePreviewPath.empty())
                        {
                            std::wstring p3 = savePreviewPath;
                            size_t dot = p3.find_last_of(L'.');
                            p3 = (dot == std::wstring::npos ? p3 : p3.substr(0, dot)) +
                                 (c.keying.lightClear ? L"_light_clear.png" : L"_light_uniform.png");
                            SaveBgraToPng(static_cast<const uint32_t*>(bits3), w3, h3, p3);
                        }
                        for (int k = 0; k < 3; ++k)
                        {
                            POINT pt = clientPts[k];
                            ClientToScreen(lightChild.hwnd, &pt);
                            int sx3 = std::clamp(static_cast<int>(pt.x - rc3.left), 0, w3 - 1);
                            int sy3 = std::clamp(static_cast<int>(pt.y - rc3.top), 0, h3 - 1);
                            uint32_t c3 = static_cast<const uint32_t*>(bits3)[static_cast<size_t>(sy3) * w3 + sx3];
                            rgb[k][0] = static_cast<int>((c3 >> 16) & 0xFF);
                            rgb[k][1] = static_cast<int>((c3 >> 8) & 0xFF);
                            rgb[k][2] = static_cast<int>(c3 & 0xFF);
                        }
                        ok3 = true;
                    }
                    SelectObject(mdc3, old3);
                }
                if (bmp3) DeleteObject(bmp3);
                if (mdc3) DeleteDC(mdc3);
                return ok3;
            };

            const POINT pts[3] = { { 40, 40 }, { 220, 180 }, { 124, 92 } }; // black text block, white bg, blue button
            int rgb[3][3]{};
            if (!savePreviewPath.empty())
            {
                int rgbU[3][3]{};
                capture3(pxCfg, pts, rgbU); // uniform reference image for visual comparison
            }
            tw::AppConfig clearCfg = pxCfg;
            clearCfg.keying.lightClear = true;
            bool capOk13 = capture3(clearCfg, pts, rgb);
            bool keyed13 = mgr.IsPaneKeyingEffectAttached(lightChild.hwnd);
            bool light13 = mgr.IsPaneLight(lightChild.hwnd);
            auto luma = [](const int (&c)[3]) { return (c[0] * 2126 + c[1] * 7152 + c[2] * 722) / 10000; };
            int blackL = luma(rgb[0]);
            int whiteL = luma(rgb[1]);
            // White bg must let the azure test wallpaper through (blue cast, not pure white),
            // stay bright (light frosted glass), while black text stays dark and the blue button stays saturated.
            bool textSolid = blackL <= 60;
            bool bgSeeThrough = (rgb[1][2] - rgb[1][0]) >= 15 && rgb[1][0] <= 240;
            bool bgBright = whiteL >= 170;
            bool colorKept = rgb[2][2] > rgb[2][0] + 90;
            std::snprintf(buf, sizeof(buf),
                          "light=%d keyed=%d black=(%d,%d,%d) whiteBg=(%d,%d,%d) btn=(%d,%d,%d) | textSolid=%d seeThrough=%d bright=%d colorKept=%d",
                          light13 ? 1 : 0, keyed13 ? 1 : 0,
                          rgb[0][0], rgb[0][1], rgb[0][2], rgb[1][0], rgb[1][1], rgb[1][2], rgb[2][0], rgb[2][1], rgb[2][2],
                          textSolid ? 1 : 0, bgSeeThrough ? 1 : 0, bgBright ? 1 : 0, colorKept ? 1 : 0);
            check(capOk13 && light13 && keyed13 && textSolid && bgSeeThrough && bgBright && colorKept,
                  "Test 13 (light_clear: light window keyed like dark mode, white bg see-through, text solid)", buf);
        }
        DeleteFileW(bmpPath.c_str());

        bool pxOk = capOk &&
                    br >= 0 && br <= 40 && bg <= 58 && bb <= 76 &&
                    wr >= 168 && wr <= 218 && wb >= wr + 16 && wb <= 240 &&
                    sidR < wr && (wr - sidR) >= 4 && (wr - sidR) <= 16 &&
                    btnB > btnR + 90;
        std::snprintf(buf, sizeof(buf),
                      "capOk=%d err=%lu blackRGB=(%d,%d,%d) whiteBgRGB=(%d,%d,%d) sidebarRGB=(%d,%d,%d) btnRGB=(%d,%d,%d) blueShift=%d",
                      capOk ? 1 : 0, static_cast<unsigned long>(capErr),
                      br, bg, bb, wr, wg, wb, sidR, sidG, sidB, btnR, btnG, btnB, wb - wr);
        check(pxOk, "Test 10 (DSH NEXT smoky frosted glass DWM pixel proof: uniform blend, no luminance cutout)", buf);

        mgr.ReloadConfig(cfg);
        PumpMessagesMs(120, &mgr);
        mgr.Sweep();
        PumpMessagesMs(120, &mgr);
    }

    // Test 8: Inverted Luminance Keying LUT Verification (Dark vs Light)
    float darkLut[64]{};
    float lightLut[64]{};
    tw::GlassCompositor::BuildKeyingLut(false, 0.18, 1.00, 0.16, 0.28, darkLut);
    tw::GlassCompositor::BuildKeyingLut(true, 0.16, 1.00, 0.78, 0.98, lightLut);
    bool lutOk = std::abs(darkLut[0] - 0.18f) < 0.01f &&
                 std::abs(darkLut[63] - 1.00f) < 0.01f &&
                 std::abs(lightLut[0] - 1.00f) < 0.01f &&
                 std::abs(lightLut[63] - 0.16f) < 0.01f &&
                 lightLut[16] > 0.99f &&
                 lightLut[61] < 0.22f;
    bool darkKeyed = mgr.IsPaneKeyingEffectAttached(darkChild.hwnd);
    bool lightUniform = !mgr.IsPaneKeyingEffectAttached(lightChild.hwnd);
    std::snprintf(buf, sizeof(buf), "dark[0]=%.2f dark[63]=%.2f | light[0]=%.2f light[63]=%.2f | darkKeyed=%d lightUniform=%d",
                  darkLut[0], darkLut[63], lightLut[0], lightLut[63], darkKeyed ? 1 : 0, lightUniform ? 1 : 0);
    check(lutOk && darkKeyed && lightUniform, "Test 8 (Dark LUT keying + Light uniform blend without luminance cutout)", buf);

    // Test 11: Dark / Light / System Preset Helpers & Explicit Policy Routing
    {
        tw::AppConfig presetCfg = tw::AppConfig::Default();
        tw::ApplyThemeSchemePreset(presetCfg, tw::ThemePolicy::Dark);
        bool darkPresetOk = (presetCfg.keying.theme == tw::ThemePolicy::Dark) &&
                            std::abs(presetCfg.focused.bgOpacity - 0.18) < 0.001 &&
                            presetCfg.wallpaper.blurRadius == 16 &&
                            std::abs(presetCfg.wallpaper.darkBaseMix - 0.35) < 0.001 &&
                            std::abs(presetCfg.wallpaper.darkBrightness - 0.53) < 0.001;

        tw::ApplyThemeSchemePreset(presetCfg, tw::ThemePolicy::Light);
        bool lightPresetOk = (presetCfg.keying.theme == tw::ThemePolicy::Light) &&
                             std::abs(presetCfg.focused.lightBgOpacity - 0.68) < 0.001 &&
                             presetCfg.wallpaper.blurRadius == 16 &&
                             std::abs(presetCfg.wallpaper.lightBaseMix - 0.35) < 0.001 &&
                             std::abs(presetCfg.focused.tintOpacity - 0.14) < 0.001 &&
                             std::abs(presetCfg.wallpaper.lightBrightness - 1.00) < 0.001 &&
                             std::abs(presetCfg.wallpaper.darkBrightness - 0.53) < 0.001; // light preset leaves dark value alone

        tw::AppConfig sysCfg = tw::AppConfig::Default();
        tw::ApplyThemeSchemePreset(sysCfg, tw::ThemePolicy::System);
        bool sysFollows = tw::IsSystemLightTheme();
        bool sysPresetOk = (sysCfg.keying.theme == tw::ThemePolicy::System) &&
                           (sysCfg.wallpaper.blurRadius == 16);

        // Legacy v1 config auto-migration
        bool migrateOk = false;
        {
            wchar_t tdir[MAX_PATH]{};
            GetTempPathW(ARRAYSIZE(tdir), tdir);
            std::wstring ypath = std::wstring(tdir) + L"twnew_v1_cfg.yaml";
            FILE* yf = nullptr;
            if (_wfopen_s(&yf, ypath.c_str(), L"wb") == 0 && yf)
            {
                const char* y =
                    "glass:\n  mode: hybrid\nkeying:\n  focused_light_bg_opacity: 0.16\nwallpaper:\n  light_base_color: \"#F8FAFF\"\n";
                std::fwrite(y, 1, std::strlen(y), yf);
                std::fclose(yf);
                tw::AppConfig mig = tw::AppConfig::Load(ypath);
                migrateOk = std::abs(mig.focused.lightBgOpacity - 0.68) < 0.001 &&
                            mig.wallpaper.lightBaseColor.r == 30 &&
                            mig.wallpaper.lightBaseColor.g == 35 &&
                            mig.configVersion == 2;
                DeleteFileW(ypath.c_str());
            }
        }

        // Force Light policy even on darkChild
        tw::AppConfig forceLight = presetCfg;
        forceLight.wallpaper.source = "static";
        forceLight.ignoreFullscreen = false;
        mgr.ReloadConfig(forceLight);
        PumpMessagesMs(120, &mgr);
        mgr.Sweep();
        PumpMessagesMs(120, &mgr);
        bool darkForcedLight = mgr.IsPaneLight(darkChild.hwnd);

        std::snprintf(buf, sizeof(buf), "darkPreset=%d lightPreset=%d sysPreset=%d (sysLight=%d) forcedLight=%d migrateV1=%d",
                      darkPresetOk ? 1 : 0, lightPresetOk ? 1 : 0, sysPresetOk ? 1 : 0,
                      sysFollows ? 1 : 0, darkForcedLight ? 1 : 0, migrateOk ? 1 : 0);
        check(darkPresetOk && lightPresetOk && sysPresetOk && darkForcedLight && migrateOk,
              "Test 11 (Theme scheme presets Dark/Light/System & forced policy routing)", buf);

        mgr.ReloadConfig(cfg);
        PumpMessagesMs(120, &mgr);
        mgr.Sweep();
        PumpMessagesMs(120, &mgr);
    }

    // Test 9: Live In-Place Dark -> Light Theme Switch
    bool wasDark = !mgr.IsPaneLight(darkChild.hwnd);
    bool wasKeyed = mgr.IsPaneKeyingEffectAttached(darkChild.hwnd);
    SendMessageW(darkChild.hwnd, kMsgSetLightMode, 1, 0);
    PumpMessagesMs(80, &mgr);
    mgr.ReevaluateThemes(true);
    PumpMessagesMs(120, &mgr);
    bool becameLight = mgr.IsPaneLight(darkChild.hwnd);
    bool nowUniform = !mgr.IsPaneKeyingEffectAttached(darkChild.hwnd);
    bool stillFront = mgr.IsPaneInFrontOfTarget(darkChild.hwnd);
    std::snprintf(buf, sizeof(buf), "wasDark=%d wasKeyed=%d becameLight=%d nowUniform=%d stillFront=%d unexpectedDetaches=%zu",
                  wasDark ? 1 : 0, wasKeyed ? 1 : 0, becameLight ? 1 : 0, nowUniform ? 1 : 0, stillFront ? 1 : 0, mgr.UnexpectedDetachCount());
    check(wasDark && wasKeyed && becameLight && nowUniform && stillFront && mgr.UnexpectedDetachCount() == 0,
          "Test 9 (Live Dark -> Light in-place theme switch without detach)", buf);
    SendMessageW(darkChild.hwnd, kMsgSetLightMode, 0, 0);
    PumpMessagesMs(60, &mgr);

    // Test 6: Dark Starfield Wallpaper Capture & Fingerprint Skip
    SpawnedChild starChild;
    SpawnChild(exePath, binDir.c_str(), L"star", kChildClassStar, starChild);
    PumpMessagesMs(120, &mgr);
    bool rendered1 = false;
    bool capOk1 = mgr.TestCaptureWallpaperWindow(starChild.hwnd, rendered1);
    bool rendered2 = false;
    bool capOk2 = mgr.TestCaptureWallpaperWindow(starChild.hwnd, rendered2);
    std::snprintf(buf, sizeof(buf), "capOk1=%d rendered1=%d capOk2=%d rendered2=%d",
                  capOk1 ? 1 : 0, rendered1 ? 1 : 0, capOk2 ? 1 : 0, rendered2 ? 1 : 0);
    check(capOk1 && rendered1 && capOk2 && !rendered2,
          "Test 6 (Dark starfield wallpaper capture & fingerprint cache)", buf);
    CloseChild(starChild);

    // Test 7: Chrome-style captionless owned popup remains clickable, unobstructed, and un-paned
    size_t countBeforePopup = mgr.Stats().totalManaged;
    AllowSetForegroundWindow(darkChild.pi.dwProcessId);
    SetForegroundWindow(darkChild.hwnd);
    BringWindowToTop(darkChild.hwnd);
    PumpMessagesMs(80, &mgr);

    HWND popupHwnd = reinterpret_cast<HWND>(SendMessageW(darkChild.hwnd, kMsgToggleOwnedPopup, 1, 0));
    SetWindowPos(popupHwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    PumpMessagesMs(120, &mgr);
    mgr.Sweep();
    PumpMessagesMs(120, &mgr);

    RECT popRc{};
    GetWindowRect(popupHwnd, &popRc);
    POINT popPt{ popRc.right - 30, (popRc.top + popRc.bottom) / 2 };
    HWND popHit = WindowFromPoint(popPt);
    wchar_t hitCls[64]{};
    if (popHit) GetClassNameW(popHit, hitCls, ARRAYSIZE(hitCls));
    bool popupUnpaned = (mgr.Stats().totalManaged == countBeforePopup);
    bool darkPaneNotTopmost = !mgr.IsPaneTopmost(darkChild.hwnd);
    bool darkPaneStillFront = mgr.IsPaneInFrontOfTarget(darkChild.hwnd);
    std::snprintf(buf, sizeof(buf), "popupHwnd=0x%llX hit=0x%llX(%ls) unpaned=%d notTopmost=%d frontOfTarget=%d",
                  static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(popupHwnd)),
                  static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(popHit)),
                  hitCls,
                  popupUnpaned ? 1 : 0, darkPaneNotTopmost ? 1 : 0, darkPaneStillFront ? 1 : 0);
    check(popupHwnd != nullptr && popHit == popupHwnd && popupUnpaned && darkPaneNotTopmost && darkPaneStillFront,
          "Test 7 (Chrome-style captionless owned popup unobstructed & un-paned)", buf);

    SendMessageW(darkChild.hwnd, kMsgToggleOwnedPopup, 0, 0);
    PumpMessagesMs(80, &mgr);

    // Test 5: Explicit Behind Mode WS_EX_LAYERED + Clean Teardown & Restoration
    tw::AppConfig behindCfg = cfg;
    tw::AppRule behindRule;
    behindRule.name = "VerifyBehind";
    behindRule.enabled = true;
    behindRule.classes.push_back("TWNew_VerifyChildLight");
    behindRule.hasMode = true;
    behindRule.mode = tw::GlassMode::Behind;
    behindCfg.rules.push_back(std::move(behindRule));
    mgr.ReloadConfig(behindCfg);
    PumpMessagesMs(120, &mgr);
    mgr.Sweep();
    PumpMessagesMs(120, &mgr);
    bool behindLayeredSet = (GetWindowLongPtrW(lightChild.hwnd, GWL_EXSTYLE) & WS_EX_LAYERED) != 0;
    bool behindPaneOk = mgr.IsPaneBehindTarget(lightChild.hwnd);

    mgr.Shutdown();
    LONG_PTR restoredEx = GetWindowLongPtrW(lightChild.hwnd, GWL_EXSTYLE);
    std::wstring journal = tw::JoinPath(tw::AppDataDir(), L"journal.tsv");
    bool journalGone = (GetFileAttributesW(journal.c_str()) == INVALID_FILE_ATTRIBUTES);
    std::snprintf(buf, sizeof(buf), "behindSet=%d behindPane=%d lightLayeredCleared=%d, journalGone=%d",
                  behindLayeredSet ? 1 : 0, behindPaneOk ? 1 : 0,
                  (restoredEx & WS_EX_LAYERED) == 0 ? 1 : 0, journalGone ? 1 : 0);
    check(behindLayeredSet && behindPaneOk && (restoredEx & WS_EX_LAYERED) == 0 && journalGone,
          "Test 5 (Behind mode attach + clean shutdown, WS_EX_LAYERED stripped & journal cleared)", buf);

    CloseChild(lightChild);
    CloseChild(topmostChild);
    CloseChild(siblingChild);
    CloseChild(darkChild);

    CoUninitialize();
    std::printf("\nResult: %d failure(s).\n", failures);
    return failures == 0 ? 0 : 1;
}
