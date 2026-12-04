# Antigravity / VS Code / Windows Terminal 原生零垫片毛玻璃指南

> Chromium / Electron（Antigravity、VS Code、Chrome、Edge）默认使用内部不透明合成层，纯外部无法在不破坏性能的情况下让代码编辑区变透明。最高性能（0 垫片、0 拖动延迟、原生 GPU 合成）的做法是让应用**内部背景透明 + Windows 原生 Acrylic**。

---

## 1. Windows Terminal（官方原生支持）

打开 Windows Terminal 设置 (`Ctrl + ,`) → 左下角「打开 JSON 文件」，在 `profiles.defaults` 中加入：

```json
{
  "profiles": {
    "defaults": {
      "useAcrylic": true,
      "opacity": 72
    }
  }
}
```

也可以参考同目录下的 [windows-terminal-snippet.json](windows-terminal-snippet.json)。

---

## 2. Antigravity / VS Code（零垫片原生 Acrylic）

推荐两个免费扩展方案（二选一）：

### 方案 1：Vibrancy Continued 扩展（推荐，无需手改系统属性）
1. 在扩展商店搜索安装 **Vibrancy Continued** (`illixion.vscode-vibrancy-continued`)。
2. 在 `settings.json` 中添加：
   ```json
   "vscode_vibrancy.type": "acrylic",
   "vscode_vibrancy.opacity": 0.25,
   "vscode_vibrancy.theme": "Default Dark"
   ```
3. 按 `Ctrl + Shift + P` 执行 `Reload Vibrancy` 并重启编辑器即可。

### 方案 2：Custom CSS and JS Loader + 透明窗口标志
配合启动参数 `--enable-transparent-visuals`（或在支持的分支开启窗口透明背景），注入同目录下的 [glass-theme.css](glass-theme.css) 使工作区/侧边栏底色变为半透明 `rgba(...)`，从而直接透出 Windows 11 DWM 原生 Acrylic。

---

## 3. 生态组合推荐（全部零垫片类原生）

| 区域 | 推荐工具 | 原理（为什么不卡） |
|---|---|---|
| **任务栏** | **TranslucentTB** | 直接修改系统任务栏内部合成状态，**不是垫片**，0 延迟 |
| **资源管理器** | **ExplorerBlurMica** | 定向挂接 Explorer 进程启用 DWM Acrylic/Mica + 修复文字透明 |
| **所有经典 Win32 软件** | **TranslucentWindowsNew (本工具)** | DWM 原生材质 + 定向 `BeginPaint/EndPaint` 32bpp Alpha 修复，**无垫片窗口** |
| **开始菜单 / 动作中心** | **Windhawk** (Translucent Start Menu Mod) | WinUI 内部 XAML 视觉树样式注入，零外部遮罩 |
