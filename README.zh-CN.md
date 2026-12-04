# TranslucentWindowsNew

> **注意：** 为获得本项目的最佳效果，请在 Windows 设置以及你常用的软件中开启深色模式。浅色模式毛玻璃界面仍处于实验阶段，有待进一步完善。

[English](README.md) | **简体中文**

---

## 是什么

一个面向 **Windows 11（24H2）** 的毛玻璃引擎。它用 GPU 合成一份模糊后的壁纸，垫在**任意**软件窗口背后，比如资源管理器、微信、飞书、VS Code / Antigravity、Windows Terminal、Process Hacker 等。不注入、也不修改目标软件。相较于上一个translucent-windows项目，GPU占用降低了10%.

- **深色窗口**：抠掉深色背景，透出壁纸，文字和图标保持实心。
- **浅色窗口**（实验性）：把白底抠成半透明，背后换成亮磨砂壁纸，黑字保持实心。
- 拖动、缩放窗口时玻璃实时跟随，支持动态壁纸；暂停或退出时还原所有窗口。

## 参数调节

从托盘图标打开 **控制中心**，改完点「应用并保存」。也可以直接编辑 `config.yaml`，保存后约 1 秒自动生效。

| 控制中心 | `config.yaml` 键 | 范围 | 作用 |
|---|---|---|---|
| 玻璃模式 | `glass.mode` | `hybrid` / `dwm_shared` / `behind` | 推荐 `hybrid`；`behind` 是旧版分层模式 |
| 主题方案 | `keying.theme` | 自动 / 浅色 / 深色 | 载入深色或浅色预设；自动 = 逐窗口识别深浅 |
| 浅色窗口通透 | `keying.light_clear` | 开 / 关 | 让浅色窗口像深色一样透；关 = 旧版整窗均匀半透 |
| 圆角半径 | `glass.corner_radius_dip` | 0–24 px | 玻璃圆角大小 |
| 深色 / 失焦背景保留度 | `bg_opacity` | 0–60 % | 深色窗口背景保留多少，越小越透 |
| 浅色白底保留度 | `light_clear_bg_opacity` | 5–60 % | 开启「浅色窗口通透」时，白底保留多少 |
| 着色浓度 | `tint_opacity` | 0–40 % | 壁纸与窗口之间的一层着色 |
| 壁纸来源 | `wallpaper.source` | `auto` / `static` / `file` | `auto` 兼容动态壁纸 |
| 模糊半径 | `wallpaper.blur_radius` | 4–48 | 磨砂强度 |
| 色彩饱和度 | `wallpaper.saturation` | 0.50–2.50 | 壁纸颜色浓淡 |
| 深色 / 浅色底色混合 | `dark_base_mix` / `light_base_mix` | 0–70 % | 壁纸向底色混合的比例，提高文字可读性 |
| 玻璃亮度 | `dark_brightness` / `light_brightness` | 30–200 % | 背景亮度，深浅各一个（默认深色 0.53、浅色 1.00） |

**快捷键：** `Ctrl+Alt+Shift+P` 暂停（还原所有窗口）/ 恢复 · `Ctrl+Alt+Shift+Q` 退出并还原

## 安装

**安装程序（推荐）**

1. 运行 `TranslucentWindowsNew-Setup.exe`（编译后在 `dist\` 目录）。
2. 选择安装目录。默认 `%LOCALAPPDATA%\Programs\TranslucentWindowsNew`，无需管理员权限。可选创建快捷方式、开机自启。
3. 覆盖升级会保留原有 `config.yaml`。卸载可在「设置 → 应用」或开始菜单中进行。

静默安装：`TranslucentWindowsNew-Setup.exe --silent --dir "C:\Path" [--autostart] [--no-launch]`

**免安装**

双击 `启动.cmd`。如果也要让任务管理器、Process Hacker 等管理员窗口生效，请用 `启动(管理员).cmd`，或在控制中心点「以管理员重启」。

**从源码编译**

需要 Visual Studio 2019 Build Tools（MSVC v142）和 Windows SDK `10.0.26100.0`。

```bat
build.bat              :: 生成 bin\TranslucentWindowsNew.exe 和 dist\TranslucentWindowsNew-Setup.exe
bin\pane_verify.exe    :: 自检
```

异常退出后如果有窗口仍是半透明，运行 `TranslucentWindowsNew.exe --restore` 即可还原。
