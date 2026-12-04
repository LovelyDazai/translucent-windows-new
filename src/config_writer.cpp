#include "config_writer.h"
#include "common.h"

#include <cstdio>
#include <sstream>

namespace tw
{
namespace
{
std::string BoolStr(bool v)
{
    return v ? "true" : "false";
}

std::string ColorStr(ColorRgb c)
{
    char buf[16];
    std::snprintf(buf, sizeof(buf), "\"#%02X%02X%02X\"", c.r, c.g, c.b);
    return buf;
}

std::string FloatStr(double v, int precision = 2)
{
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.*f", precision, v);
    return buf;
}

std::string QuoteYamlString(const std::string& s, bool alwaysQuote = false)
{
    if (s.empty()) return "\"\"";

    bool needsQuote = alwaysQuote;
    if (!needsQuote)
    {
        if (s.front() == ' ' || s.back() == ' ' || s.front() == '\t' || s.back() == '\t')
        {
            needsQuote = true;
        }
        else
        {
            for (char c : s)
            {
                if (c == '#' || c == ':' || c == '"' || c == '\'' || c == '[' || c == ']' || c == '{' || c == '}' || c == ',')
                {
                    needsQuote = true;
                    break;
                }
            }
        }
    }

    if (!needsQuote) return s;

    // AppConfig::Unquote strips outer quotes without unescaping, so pick a quote char not in s.
    if (s.find('"') == std::string::npos) return "\"" + s + "\"";
    if (s.find('\'') == std::string::npos) return "'" + s + "'";
    return "\"" + s + "\"";
}

void WriteStyleBlock(std::ostringstream& os, const std::string& indent, const GlassStyle& st)
{
    os << indent << "glass_color: " << ColorStr(st.glassColor) << "\n";
    os << indent << "light_glass_color: " << ColorStr(st.lightGlassColor) << "\n";
    os << indent << "tint_opacity: " << FloatStr(st.tintOpacity, 2) << "\n";
    os << indent << "sheen_alpha: " << st.sheenAlpha << "\n";
    os << indent << "bg_opacity: " << FloatStr(st.bgOpacity, 2) << "\n";
    os << indent << "light_bg_opacity: " << FloatStr(st.lightBgOpacity, 2) << "\n";
    os << indent << "light_clear_bg_opacity: " << FloatStr(st.lightClearBgOpacity, 2) << "\n";
    os << indent << "text_opacity: " << FloatStr(st.textOpacity, 2) << "\n";
    os << indent << "behind_opacity: " << st.behindOpacity << "\n";
    os << indent << "light_behind_opacity: " << st.lightBehindOpacity << "\n";
}

void WriteStringList(std::ostringstream& os, const std::string& indent, const std::vector<std::string>& items)
{
    for (const auto& item : items)
    {
        os << indent << "- " << QuoteYamlString(item) << "\n";
    }
}
} // namespace

bool SaveConfigYaml(const std::wstring& path, const AppConfig& cfg, std::string* outErr)
{
    if (outErr) outErr->clear();
    if (path.empty())
    {
        if (outErr) *outErr = "Config path is empty.";
        return false;
    }

    std::ostringstream os;
    os << "# TranslucentWindowsNew — 混合 GPU 垫片毛玻璃配置\n";
    os << "# 修改保存后约 1 秒自动热重载。\n";
    os << "# 紧急热键:\n";
    os << "#   Ctrl + Alt + Shift + P : 暂停并彻底还原所有窗口 / 恢复\n";
    os << "#   Ctrl + Alt + Shift + Q : 退出并彻底还原所有窗口\n\n";

    os << "settings:\n";
    os << "  poll_interval_ms: " << cfg.pollIntervalMs << "\n";
    os << "  frame_interval_ms: " << cfg.frameIntervalMs << "\n";
    os << "  min_width: " << cfg.minWidth << "\n";
    os << "  min_height: " << cfg.minHeight << "\n";
    os << "  apply_to_dialogs: " << BoolStr(cfg.applyToDialogs) << "\n";
    os << "  ignore_fullscreen: " << BoolStr(cfg.ignoreFullscreen) << "\n";
    os << "  start_paused: " << BoolStr(cfg.startPaused) << "\n";
    os << "  debug_log: " << BoolStr(cfg.debugLog) << "\n\n";

    os << "glass:\n";
    os << "  version: 2\n";
    os << "  mode: " << GlassModeToString(cfg.mode) << "\n";
    os << "  corner_radius_dip: " << FloatStr(cfg.cornerRadiusDip, 1) << "\n";
    os << "  edge_bleed: " << cfg.edgeBleed << "\n\n";

    os << "keying:\n";
    os << "  theme: " << ThemePolicyToString(cfg.keying.theme) << "\n";
    os << "  light_clear: " << BoolStr(cfg.keying.lightClear) << "\n";
    os << "  dark_low: " << FloatStr(cfg.keying.darkLow, 2) << "\n";
    os << "  dark_high: " << FloatStr(cfg.keying.darkHigh, 2) << "\n";
    os << "  light_low: " << FloatStr(cfg.keying.lightLow, 2) << "\n";
    os << "  light_high: " << FloatStr(cfg.keying.lightHigh, 2) << "\n";
    os << "  light_median_threshold: " << FloatStr(cfg.keying.lightMedianThreshold, 2) << "\n";
    os << "  focused_bg_opacity: " << FloatStr(cfg.keying.focusedBgOpacity, 2) << "\n";
    os << "  focused_light_bg_opacity: " << FloatStr(cfg.keying.focusedLightBgOpacity, 2) << "\n";
    os << "  focused_text_opacity: " << FloatStr(cfg.keying.focusedTextOpacity, 2) << "\n";
    os << "  unfocused_bg_opacity: " << FloatStr(cfg.keying.unfocusedBgOpacity, 2) << "\n";
    os << "  unfocused_light_bg_opacity: " << FloatStr(cfg.keying.unfocusedLightBgOpacity, 2) << "\n";
    os << "  unfocused_text_opacity: " << FloatStr(cfg.keying.unfocusedTextOpacity, 2) << "\n\n";

    os << "wallpaper:\n";
    os << "  source: " << QuoteYamlString(cfg.wallpaper.source.empty() ? "auto" : cfg.wallpaper.source) << "\n";
    os << "  file: " << QuoteYamlString(cfg.wallpaper.file, true) << "\n";
    os << "  live_fps: " << cfg.wallpaper.liveFps << "\n";
    os << "  blur_radius: " << cfg.wallpaper.blurRadius << "\n";
    os << "  saturation: " << FloatStr(cfg.wallpaper.saturation, 2) << "\n";
    os << "  dark_brightness: " << FloatStr(cfg.wallpaper.darkBrightness, 2) << "\n";
    os << "  light_brightness: " << FloatStr(cfg.wallpaper.lightBrightness, 2) << "\n";
    os << "  dark_max_luma: " << FloatStr(cfg.wallpaper.darkMaxLuma, 2) << "\n";
    os << "  dark_base_color: " << ColorStr(cfg.wallpaper.darkBaseColor) << "\n";
    os << "  dark_base_mix: " << FloatStr(cfg.wallpaper.darkBaseMix, 2) << "\n";
    os << "  light_base_color: " << ColorStr(cfg.wallpaper.lightBaseColor) << "\n";
    os << "  light_base_mix: " << FloatStr(cfg.wallpaper.lightBaseMix, 2) << "\n";
    os << "  light_clear_base_color: " << ColorStr(cfg.wallpaper.lightClearColor) << "\n";
    os << "  light_clear_base_mix: " << FloatStr(cfg.wallpaper.lightClearMix, 2) << "\n\n";

    os << "default:\n";
    os << "  focused:\n";
    WriteStyleBlock(os, "    ", cfg.focused);
    os << "  unfocused:\n";
    WriteStyleBlock(os, "    ", cfg.unfocused);
    os << "\n";

    os << "ignore:\n";
    if (cfg.ignoreClasses.empty())
    {
        os << "  classes: []\n";
    }
    else
    {
        os << "  classes:\n";
        WriteStringList(os, "    ", cfg.ignoreClasses);
    }
    if (cfg.ignoreProcesses.empty())
    {
        os << "  processes: []\n";
    }
    else
    {
        os << "  processes:\n";
        WriteStringList(os, "    ", cfg.ignoreProcesses);
    }
    os << "\n";

    os << "applications:\n";
    for (const auto& rule : cfg.rules)
    {
        os << "  - name: " << QuoteYamlString(rule.name, true) << "\n";
        os << "    enabled: " << BoolStr(rule.enabled) << "\n";
        if (!rule.processes.empty())
        {
            os << "    processes:\n";
            WriteStringList(os, "      ", rule.processes);
        }
        if (!rule.classes.empty())
        {
            os << "    classes:\n";
            WriteStringList(os, "      ", rule.classes);
        }
        if (!rule.titles.empty())
        {
            os << "    titles:\n";
            WriteStringList(os, "      ", rule.titles);
        }
        if (rule.hasMode)
        {
            os << "    mode: " << GlassModeToString(rule.mode) << "\n";
        }
        if (rule.hasTheme)
        {
            os << "    theme: " << ThemePolicyToString(rule.theme) << "\n";
        }
        if (rule.hasFocused)
        {
            os << "    focused:\n";
            WriteStyleBlock(os, "      ", rule.focused);
        }
        if (rule.hasUnfocused)
        {
            os << "    unfocused:\n";
            WriteStyleBlock(os, "      ", rule.unfocused);
        }
    }

    const std::string content = os.str();
    EnsureDir(DirName(path));

    std::wstring tmpPath = path + L".tmp." + std::to_wstring(GetCurrentProcessId());
    HANDLE hFile = CreateFileW(
        tmpPath.c_str(),
        GENERIC_WRITE,
        0,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (hFile == INVALID_HANDLE_VALUE)
    {
        if (outErr) *outErr = "CreateFileW temp failed (code " + std::to_string(GetLastError()) + ").";
        return false;
    }

    size_t writtenTotal = 0;
    while (writtenTotal < content.size())
    {
        DWORD chunk = static_cast<DWORD>(content.size() - writtenTotal);
        DWORD written = 0;
        if (!WriteFile(hFile, content.data() + writtenTotal, chunk, &written, nullptr) || written == 0)
        {
            DWORD err = GetLastError();
            CloseHandle(hFile);
            DeleteFileW(tmpPath.c_str());
            if (outErr) *outErr = "WriteFile failed (code " + std::to_string(err) + ").";
            return false;
        }
        writtenTotal += written;
    }

    FlushFileBuffers(hFile);
    CloseHandle(hFile);

    if (!MoveFileExW(tmpPath.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        DWORD err = GetLastError();
        DeleteFileW(tmpPath.c_str());
        if (outErr) *outErr = "MoveFileExW failed (code " + std::to_string(err) + ").";
        return false;
    }

    return true;
}
} // namespace tw
