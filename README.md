# TranslucentWindowsNew

> **Attention:** To enable the best result of this project, you should open the dark mode in your Windows settings and also in software you usually use, the light mode glass UI is experimental and needs further improvement.

**English** | [简体中文](README.zh-CN.md)

---

## What is it

A frosted-glass ("acrylic") engine for **Windows 11 (24H2)**. It puts a blurred, GPU-composited copy of your wallpaper behind **any** app window — Explorer, WeChat, Feishu, VS Code / Antigravity, Windows Terminal, Process Hacker, etc. — without hooking or modifying the apps themselves.Comparing to the previous translucent-windows project,GPU usage has been reduced by 10%.

- **Dark windows**: the dark background is keyed out so the wallpaper shows through, while text and icons stay fully solid.
- **Light windows** *(experimental)*: the white background is keyed out over a bright frosted wallpaper, and dark text stays solid.
- Follows windows instantly while moving or resizing, supports animated wallpapers, and restores every window when paused or closed.

## Settings

Open the **Control Center** (tray icon → *Open Control Center*). After changing anything, click **Apply & Save**. You can also edit `config.yaml` directly, and it hot-reloads within about 1 s.

| Control Center | `config.yaml` key | Range | What it does |
|---|---|---|---|
| Glass mode | `glass.mode` | `hybrid` / `dwm_shared` / `behind` | `hybrid` is recommended. `behind` is the legacy layered mode. |
| Theme scheme | `keying.theme` | auto / light / dark | Loads the dark or light preset. *Auto* detects each window separately. |
| Light window clear | `keying.light_clear` | on / off | Makes light windows see-through like dark ones. Off = old uniform translucency. |
| Corner radius | `glass.corner_radius_dip` | 0–24 px | Rounds the corners of the glass. |
| Dark / unfocused background kept | `bg_opacity` | 0–60 % | How much of a dark window's background stays. Lower = more transparent. |
| Light white-bg kept | `light_clear_bg_opacity` | 5–60 % | Same idea for light windows (when *light clear* is on). |
| Tint strength | `tint_opacity` | 0–40 % | A color layer between the wallpaper and the window. |
| Wallpaper source | `wallpaper.source` | `auto` / `static` / `file` | `auto` also captures animated wallpapers. |
| Blur radius | `wallpaper.blur_radius` | 4–48 | How strong the frosting is. |
| Saturation | `wallpaper.saturation` | 0.50–2.50 | Wallpaper color intensity. |
| Dark / light base mix | `dark_base_mix` / `light_base_mix` | 0–70 % | Mixes the wallpaper toward a base color for readability. |
| Glass brightness | `dark_brightness` / `light_brightness` | 30–200 % | Backdrop brightness, set separately for each scheme (defaults: dark 0.53, light 1.00). |

**Hotkeys:** `Ctrl+Alt+Shift+P` pause / resume (pausing restores all windows) · `Ctrl+Alt+Shift+Q` quit and restore.

## Installation

**Installer (recommended)**

1. Run `TranslucentWindowsNew-Setup.exe` (found in `dist\` after building).
2. Choose a folder. The default `%LOCALAPPDATA%\Programs\TranslucentWindowsNew` does not need admin rights. You can optionally add shortcuts and start with Windows.
3. Upgrading keeps your existing `config.yaml`. To uninstall, use *Settings → Apps* or the Start Menu entry.

Silent install: `TranslucentWindowsNew-Setup.exe --silent --dir "C:\Path" [--autostart] [--no-launch]`

**Portable**

Run `启动.cmd`. To also cover elevated windows such as Task Manager or Process Hacker, run `启动(管理员).cmd`, or click *Restart as Admin* in the Control Center.

**Build from source**

Requires Visual Studio 2019 Build Tools (MSVC v142) and Windows SDK `10.0.26100.0`.

```bat
build.bat              :: -> bin\TranslucentWindowsNew.exe, dist\TranslucentWindowsNew-Setup.exe
bin\pane_verify.exe    :: self-test
```

If a window was left translucent after a crash, run `TranslucentWindowsNew.exe --restore`.
