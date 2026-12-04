#include "config.h"
#include "common.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace tw
{
namespace
{
bool WildcardMatch(const std::string& value, const std::string& pattern)
{
    std::string p = TrimAscii(pattern);
    if (p == "*") return true;
    if (p.empty()) return false;

    std::string vLow = ToLowerAscii(value);
    size_t start = 0;
    while (start < p.size())
    {
        size_t sep = p.find_first_of("|;", start);
        std::string part = TrimAscii(sep == std::string::npos ? p.substr(start) : p.substr(start, sep - start));
        start = (sep == std::string::npos) ? p.size() : sep + 1;
        if (part.empty()) continue;

        std::string partLow = ToLowerAscii(part);
        size_t star = partLow.find('*');
        if (star == std::string::npos)
        {
            if (vLow == partLow) return true;
        }
        else
        {
            size_t lastStar = partLow.rfind('*');
            std::string left = partLow.substr(0, star);
            std::string right = partLow.substr(lastStar + 1);
            if (vLow.size() >= left.size() + right.size() &&
                vLow.compare(0, left.size(), left) == 0 &&
                vLow.compare(vLow.size() - right.size(), right.size(), right) == 0)
            {
                return true;
            }
        }
    }
    return false;
}

bool ListMatches(const std::vector<std::string>& list, const std::string& val)
{
    for (const auto& pat : list)
    {
        if (WildcardMatch(val, pat)) return true;
    }
    return false;
}

std::string StripYamlComment(const std::string& line)
{
    bool inSingle = false;
    bool inDouble = false;
    for (size_t i = 0; i < line.size(); ++i)
    {
        char c = line[i];
        if (c == '\'' && !inDouble) inSingle = !inSingle;
        else if (c == '"' && !inSingle) inDouble = !inDouble;
        else if (c == '#' && !inSingle && !inDouble)
        {
            if (i == 0 || line[i - 1] == ' ' || line[i - 1] == '\t')
                return line.substr(0, i);
        }
    }
    return line;
}

std::string Unquote(std::string s)
{
    s = TrimAscii(s);
    if (s.size() >= 2 && ((s.front() == '"' && s.back() == '"') || (s.front() == '\'' && s.back() == '\'')))
    {
        return s.substr(1, s.size() - 2);
    }
    return s;
}

bool ParseBool(const std::string& s, bool fallback)
{
    std::string l = ToLowerAscii(Unquote(s));
    if (l == "true" || l == "yes" || l == "on" || l == "1") return true;
    if (l == "false" || l == "no" || l == "off" || l == "0") return false;
    return fallback;
}

int ParseInt(const std::string& s, int fallback)
{
    std::string t = Unquote(s);
    if (t.empty()) return fallback;
    char* end = nullptr;
    long v = std::strtol(t.c_str(), &end, 10);
    if (end == t.c_str() || *end != '\0') return fallback;
    return static_cast<int>(v);
}

double ParseDouble(const std::string& s, double fallback)
{
    std::string t = Unquote(s);
    if (t.empty()) return fallback;
    char* end = nullptr;
    double v = std::strtod(t.c_str(), &end);
    if (end == t.c_str() || *end != '\0') return fallback;
    return v;
}

ColorRgb ParseColor(const std::string& s, ColorRgb fallback)
{
    std::string t = Unquote(s);
    if (!t.empty() && t[0] == '#') t.erase(0, 1);
    if (t.size() == 6)
    {
        char* end = nullptr;
        unsigned long rgb = std::strtoul(t.c_str(), &end, 16);
        if (end && *end == '\0')
        {
            return ColorRgb{
                static_cast<uint8_t>((rgb >> 16) & 0xFF),
                static_cast<uint8_t>((rgb >> 8) & 0xFF),
                static_cast<uint8_t>(rgb & 0xFF)
            };
        }
    }
    return fallback;
}

GlassMode ParseGlassMode(const std::string& s, GlassMode fallback, bool* ok = nullptr)
{
    std::string l = ToLowerAscii(Unquote(s));
    if (ok) *ok = true;
    if (l == "hybrid") return GlassMode::Hybrid;
    if (l == "dwm_shared" || l == "front") return GlassMode::DwmShared;
    if (l == "behind") return GlassMode::Behind;
    if (ok) *ok = false;
    return fallback;
}

ThemePolicy ParseThemePolicy(const std::string& s, ThemePolicy fallback, bool* ok = nullptr)
{
    std::string l = ToLowerAscii(Unquote(s));
    if (ok) *ok = true;
    if (l == "auto") return ThemePolicy::Auto;
    if (l == "dark") return ThemePolicy::Dark;
    if (l == "light") return ThemePolicy::Light;
    if (l == "system") return ThemePolicy::System;
    if (ok) *ok = false;
    return fallback;
}

void AppendInlineOrSingle(std::vector<std::string>& out, const std::string& val)
{
    std::string t = TrimAscii(val);
    if (t.size() >= 2 && t.front() == '[' && t.back() == ']')
    {
        t = t.substr(1, t.size() - 2);
        std::stringstream ss(t);
        std::string item;
        while (std::getline(ss, item, ','))
        {
            item = Unquote(item);
            if (!item.empty()) out.push_back(item);
        }
        return;
    }
    t = Unquote(t);
    if (!t.empty()) out.push_back(t);
}

bool ApplyStyleKey(GlassStyle& st, const std::string& key, const std::string& val)
{
    if (key == "glass_color") st.glassColor = ParseColor(val, st.glassColor);
    else if (key == "light_glass_color") st.lightGlassColor = ParseColor(val, st.lightGlassColor);
    else if (key == "tint_opacity") st.tintOpacity = std::clamp(ParseDouble(val, st.tintOpacity), 0.0, 1.0);
    else if (key == "sheen_alpha") st.sheenAlpha = std::clamp(ParseInt(val, st.sheenAlpha), 0, 255);
    else if (key == "bg_opacity") st.bgOpacity = std::clamp(ParseDouble(val, st.bgOpacity), 0.0, 1.0);
    else if (key == "light_bg_opacity") st.lightBgOpacity = std::clamp(ParseDouble(val, st.lightBgOpacity), 0.0, 1.0);
    else if (key == "light_clear_bg_opacity") st.lightClearBgOpacity = std::clamp(ParseDouble(val, st.lightClearBgOpacity), 0.0, 1.0);
    else if (key == "text_opacity") st.textOpacity = std::clamp(ParseDouble(val, st.textOpacity), 0.0, 1.0);
    else if (key == "behind_opacity" || key == "target_opacity") st.behindOpacity = std::clamp(ParseInt(val, st.behindOpacity), 40, 255);
    else if (key == "light_behind_opacity") st.lightBehindOpacity = std::clamp(ParseInt(val, st.lightBehindOpacity), 40, 255);
    else return false;
    return true;
}
} // namespace

const char* GlassModeToString(GlassMode m)
{
    switch (m)
    {
    case GlassMode::Hybrid: return "hybrid";
    case GlassMode::DwmShared: return "dwm_shared";
    case GlassMode::Behind: return "behind";
    default: return "hybrid";
    }
}

const char* ThemePolicyToString(ThemePolicy t)
{
    switch (t)
    {
    case ThemePolicy::Dark: return "dark";
    case ThemePolicy::Light: return "light";
    case ThemePolicy::System: return "system";
    case ThemePolicy::Auto: default: return "auto";
    }
}

bool ResolveSchemeIsLight(ThemePolicy policy)
{
    if (policy == ThemePolicy::Light) return true;
    if (policy == ThemePolicy::Dark) return false;
    return IsSystemLightTheme();
}

void ApplyDarkThemePreset(AppConfig& cfg)
{
    cfg.cornerRadiusDip = 8.0f;
    cfg.keying.darkLow = 0.16;
    cfg.keying.darkHigh = 0.28;
    cfg.keying.focusedBgOpacity = 0.18;
    cfg.keying.unfocusedBgOpacity = 0.14;
    cfg.keying.focusedTextOpacity = 1.00;
    cfg.keying.unfocusedTextOpacity = 0.96;

    cfg.focused.bgOpacity = 0.18;
    cfg.unfocused.bgOpacity = 0.14;
    cfg.focused.textOpacity = 1.00;
    cfg.unfocused.textOpacity = 0.96;
    cfg.focused.glassColor = { 10, 16, 32 };
    cfg.unfocused.glassColor = { 10, 16, 32 };
    cfg.focused.tintOpacity = 0.14;
    cfg.unfocused.tintOpacity = 0.20;

    cfg.wallpaper.blurRadius = 16;
    cfg.wallpaper.saturation = 1.56;
    cfg.wallpaper.darkMaxLuma = 0.30;
    cfg.wallpaper.darkBaseColor = { 30, 35, 46 };
    cfg.wallpaper.darkBaseMix = 0.35;
    cfg.wallpaper.darkBrightness = 0.53;
}

void ApplyLightThemePreset(AppConfig& cfg)
{
    cfg.cornerRadiusDip = 8.0f;
    cfg.keying.lightLow = 0.78;
    cfg.keying.lightHigh = 0.98;
    cfg.keying.focusedLightBgOpacity = 0.68;
    cfg.keying.unfocusedLightBgOpacity = 0.64;
    cfg.keying.focusedTextOpacity = 1.00;
    cfg.keying.unfocusedTextOpacity = 0.96;

    cfg.focused.lightBgOpacity = 0.68;
    cfg.unfocused.lightBgOpacity = 0.64;
    cfg.focused.textOpacity = 1.00;
    cfg.unfocused.textOpacity = 0.96;
    cfg.focused.lightGlassColor = { 10, 16, 32 };
    cfg.unfocused.lightGlassColor = { 10, 16, 32 };
    cfg.focused.tintOpacity = 0.14;
    cfg.unfocused.tintOpacity = 0.20;
    cfg.focused.lightBehindOpacity = 172;
    cfg.unfocused.lightBehindOpacity = 163;

    cfg.wallpaper.blurRadius = 16;
    cfg.wallpaper.saturation = 1.56;
    cfg.wallpaper.lightBaseColor = { 30, 35, 46 };
    cfg.wallpaper.lightBaseMix = 0.35;
    cfg.wallpaper.lightBrightness = 1.00;
}

void ApplyThemeSchemePreset(AppConfig& cfg, ThemePolicy policy)
{
    cfg.keying.theme = policy;
    if (ResolveSchemeIsLight(policy))
    {
        ApplyLightThemePreset(cfg);
    }
    else
    {
        ApplyDarkThemePreset(cfg);
    }
}

bool AppRule::Matches(const std::string& proc, const std::string& cls, const std::string& title) const
{
    if (!enabled) return false;
    if (processes.empty() && classes.empty() && titles.empty()) return false;
    if (!processes.empty() && !ListMatches(processes, proc)) return false;
    if (!classes.empty() && !ListMatches(classes, cls)) return false;
    if (!titles.empty() && !ListMatches(titles, title)) return false;
    return true;
}

AppConfig AppConfig::Default()
{
    AppConfig c;
    c.focused.glassColor = { 10, 16, 32 };
    c.focused.lightGlassColor = { 10, 16, 32 };
    c.focused.tintOpacity = 0.14;
    c.focused.sheenAlpha = 0;
    c.focused.bgOpacity = 0.18;
    c.focused.lightBgOpacity = 0.68;
    c.focused.lightClearBgOpacity = 0.28;
    c.focused.textOpacity = 1.00;
    c.focused.behindOpacity = 172;
    c.focused.lightBehindOpacity = 172;

    c.unfocused.glassColor = { 10, 16, 32 };
    c.unfocused.lightGlassColor = { 10, 16, 32 };
    c.unfocused.tintOpacity = 0.20;
    c.unfocused.sheenAlpha = 0;
    c.unfocused.bgOpacity = 0.14;
    c.unfocused.lightBgOpacity = 0.64;
    c.unfocused.lightClearBgOpacity = 0.24;
    c.unfocused.textOpacity = 0.96;
    c.unfocused.behindOpacity = 163;
    c.unfocused.lightBehindOpacity = 163;

    c.ignoreClasses = {
        "Progman",
        "WorkerW",
        "Shell_TrayWnd",
        "Shell_SecondaryTrayWnd",
        "NotifyIconOverflowWindow",
        "TaskListThumbnailWnd",
        "ForegroundStaging",
        "Windows.UI.Core.CoreWindow",
        "Xaml_WindowedPopupClass",
        "SysShadow",
        "tooltips_class32",
        "EdgeUiInputTopWndClass",
        "MultitaskingViewFrame",
        "#32768",
        "TWNew_GlassPane",
        "TWNew_SettingsUI",
        "TWNew_Installer",
        "Microsoft.UI.Content.PopupWindowSiteBridge",
        "XamlExplorerHostIslandWindow",
        "DropShadow",
        "CMenuWnd",
        "TrayMenuWnd",
        "Qt51514QWindowPopupSaveBits",
        "Qt51514QWindowPopupDropShadowSaveBits",
        "Qt51514QWindowToolSaveBits"
    };
    c.ignoreProcesses = {
        "TranslucentWindowsNew.exe",
        "TranslucentWindowsNew-Setup.exe",
        "Uninstall.exe",
        "TranslucentWindows.exe",
        "SearchHost.exe",
        "StartMenuExperienceHost.exe",
        "ShellExperienceHost.exe",
        "LockApp.exe",
        "TextInputHost.exe",
        "ScreenClippingHost.exe",
        "SnippingTool.exe",
        "NVIDIA Overlay.exe"
    };
    return c;
}

AppConfig AppConfig::Load(const std::wstring& path)
{
    AppConfig cfg = AppConfig::Default();
    cfg.path = path;

    std::ifstream in(path, std::ios::binary);
    if (!in.is_open())
    {
        cfg.warnings.push_back("Config file not found; using defaults.");
        return cfg;
    }

    enum class Section { None, Settings, Glass, Keying, Wallpaper, DefaultSec, Ignore, Applications };
    enum class Sub { None, DefFocused, DefUnfocused, IgnClasses, IgnProcs, RuleProcs, RuleClasses, RuleTitles, RuleFocused, RuleUnfocused };

    Section sec = Section::None;
    Sub sub = Sub::None;
    bool clearedIgnClasses = false;
    bool clearedIgnProcs = false;
    int loadedVersion = 1;

    std::string raw;
    int lineNo = 0;
    while (std::getline(in, raw))
    {
        ++lineNo;
        if (lineNo == 1 && raw.size() >= 3 &&
            static_cast<unsigned char>(raw[0]) == 0xEF &&
            static_cast<unsigned char>(raw[1]) == 0xBB &&
            static_cast<unsigned char>(raw[2]) == 0xBF)
        {
            raw.erase(0, 3);
        }

        std::string line = StripYamlComment(raw);
        if (TrimAscii(line).empty()) continue;

        int indent = 0;
        while (indent < static_cast<int>(line.size()) && line[static_cast<size_t>(indent)] == ' ') ++indent;
        std::string t = TrimAscii(line);

        if (indent == 0 && t.back() == ':')
        {
            std::string key = ToLowerAscii(t.substr(0, t.size() - 1));
            sub = Sub::None;
            if (key == "settings") sec = Section::Settings;
            else if (key == "glass") sec = Section::Glass;
            else if (key == "keying") sec = Section::Keying;
            else if (key == "wallpaper") sec = Section::Wallpaper;
            else if (key == "default") sec = Section::DefaultSec;
            else if (key == "ignore") sec = Section::Ignore;
            else if (key == "applications") sec = Section::Applications;
            else
            {
                sec = Section::None;
                cfg.warnings.push_back("Line " + std::to_string(lineNo) + ": unknown section '" + key + "'");
            }
            continue;
        }

        if (sec == Section::Applications)
        {
            if (t.rfind("- ", 0) == 0 && indent <= 4)
            {
                cfg.rules.emplace_back();
                sub = Sub::None;
                t = TrimAscii(t.substr(2));
                if (t.empty()) continue;
            }
            if (cfg.rules.empty()) continue;
            AppRule& r = cfg.rules.back();

            if (t.rfind("- ", 0) == 0)
            {
                std::string item = Unquote(t.substr(2));
                if (!item.empty())
                {
                    if (sub == Sub::RuleProcs) r.processes.push_back(item);
                    else if (sub == Sub::RuleClasses) r.classes.push_back(item);
                    else if (sub == Sub::RuleTitles) r.titles.push_back(item);
                }
                continue;
            }

            size_t col = t.find(':');
            if (col == std::string::npos) continue;
            std::string key = ToLowerAscii(TrimAscii(t.substr(0, col)));
            std::string val = TrimAscii(t.substr(col + 1));

            if (key == "processes")
            {
                sub = Sub::RuleProcs;
                if (!val.empty()) AppendInlineOrSingle(r.processes, val);
                continue;
            }
            if (key == "classes")
            {
                sub = Sub::RuleClasses;
                if (!val.empty()) AppendInlineOrSingle(r.classes, val);
                continue;
            }
            if (key == "titles")
            {
                sub = Sub::RuleTitles;
                if (!val.empty()) AppendInlineOrSingle(r.titles, val);
                continue;
            }
            if (key == "focused" && val.empty())
            {
                sub = Sub::RuleFocused;
                r.hasFocused = true;
                r.focused = cfg.focused;
                continue;
            }
            if (key == "unfocused" && val.empty())
            {
                sub = Sub::RuleUnfocused;
                r.hasUnfocused = true;
                r.unfocused = cfg.unfocused;
                continue;
            }

            if ((sub == Sub::RuleFocused || sub == Sub::RuleUnfocused) && indent >= 6)
            {
                GlassStyle& targetStyle = (sub == Sub::RuleFocused) ? r.focused : r.unfocused;
                if (!ApplyStyleKey(targetStyle, key, val))
                {
                    cfg.warnings.push_back("Line " + std::to_string(lineNo) + ": unknown rule style key '" + key + "'");
                }
                continue;
            }

            sub = Sub::None;
            if (key == "name") r.name = Unquote(val);
            else if (key == "enabled") r.enabled = ParseBool(val, r.enabled);
            else if (key == "mode")
            {
                bool ok = false;
                auto gm = ParseGlassMode(val, r.mode, &ok);
                if (ok) { r.hasMode = true; r.mode = gm; }
                else cfg.warnings.push_back("Line " + std::to_string(lineNo) + ": invalid mode '" + Unquote(val) + "'");
            }
            else if (key == "theme")
            {
                bool ok = false;
                auto tp = ParseThemePolicy(val, r.theme, &ok);
                if (ok) { r.hasTheme = true; r.theme = tp; }
                else cfg.warnings.push_back("Line " + std::to_string(lineNo) + ": invalid theme '" + Unquote(val) + "'");
            }
            else
            {
                cfg.warnings.push_back("Line " + std::to_string(lineNo) + ": unknown rule key '" + key + "'");
            }
            continue;
        }

        if (t.rfind("- ", 0) == 0)
        {
            std::string item = Unquote(t.substr(2));
            if (item.empty()) continue;
            if (sub == Sub::IgnClasses)
            {
                if (!clearedIgnClasses) { cfg.ignoreClasses.clear(); clearedIgnClasses = true; }
                cfg.ignoreClasses.push_back(item);
            }
            else if (sub == Sub::IgnProcs)
            {
                if (!clearedIgnProcs) { cfg.ignoreProcesses.clear(); clearedIgnProcs = true; }
                cfg.ignoreProcesses.push_back(item);
            }
            continue;
        }

        size_t col = t.find(':');
        if (col == std::string::npos) continue;
        std::string key = ToLowerAscii(TrimAscii(t.substr(0, col)));
        std::string val = TrimAscii(t.substr(col + 1));

        if (sec == Section::Settings)
        {
            if (key == "poll_interval_ms") cfg.pollIntervalMs = std::clamp(ParseInt(val, cfg.pollIntervalMs), 100, 5000);
            else if (key == "frame_interval_ms") cfg.frameIntervalMs = std::clamp(ParseInt(val, cfg.frameIntervalMs), 8, 100);
            else if (key == "min_width") cfg.minWidth = std::clamp(ParseInt(val, cfg.minWidth), 40, 1000);
            else if (key == "min_height") cfg.minHeight = std::clamp(ParseInt(val, cfg.minHeight), 40, 1000);
            else if (key == "apply_to_dialogs") cfg.applyToDialogs = ParseBool(val, cfg.applyToDialogs);
            else if (key == "ignore_fullscreen") cfg.ignoreFullscreen = ParseBool(val, cfg.ignoreFullscreen);
            else if (key == "start_paused") cfg.startPaused = ParseBool(val, cfg.startPaused);
            else if (key == "debug_log") cfg.debugLog = ParseBool(val, cfg.debugLog);
            else cfg.warnings.push_back("Line " + std::to_string(lineNo) + ": unknown settings key '" + key + "'");
        }
        else if (sec == Section::Glass)
        {
            if (key == "mode")
            {
                bool ok = false;
                auto gm = ParseGlassMode(val, cfg.mode, &ok);
                if (ok) cfg.mode = gm;
                else cfg.warnings.push_back("Line " + std::to_string(lineNo) + ": invalid glass.mode '" + Unquote(val) + "'");
            }
            else if (key == "version") { loadedVersion = ParseInt(val, 1); cfg.configVersion = loadedVersion; }
            else if (key == "corner_radius_dip") cfg.cornerRadiusDip = static_cast<float>(std::clamp(ParseDouble(val, cfg.cornerRadiusDip), 0.0, 32.0));
            else if (key == "edge_bleed") cfg.edgeBleed = std::clamp(ParseInt(val, cfg.edgeBleed), 0, 8);
            else cfg.warnings.push_back("Line " + std::to_string(lineNo) + ": unknown glass key '" + key + "'");
        }
        else if (sec == Section::Keying)
        {
            if (key == "theme")
            {
                bool ok = false;
                auto tp = ParseThemePolicy(val, cfg.keying.theme, &ok);
                if (ok) cfg.keying.theme = tp;
                else cfg.warnings.push_back("Line " + std::to_string(lineNo) + ": invalid keying.theme '" + Unquote(val) + "'");
            }
            else if (key == "light_clear") cfg.keying.lightClear = ParseBool(val, cfg.keying.lightClear);
            else if (key == "dark_low") cfg.keying.darkLow = std::clamp(ParseDouble(val, cfg.keying.darkLow), 0.0, 0.9);
            else if (key == "dark_high") cfg.keying.darkHigh = std::clamp(ParseDouble(val, cfg.keying.darkHigh), 0.05, 1.0);
            else if (key == "light_low") cfg.keying.lightLow = std::clamp(ParseDouble(val, cfg.keying.lightLow), 0.10, 0.95);
            else if (key == "light_high") cfg.keying.lightHigh = std::clamp(ParseDouble(val, cfg.keying.lightHigh), 0.20, 1.0);
            else if (key == "light_median_threshold") cfg.keying.lightMedianThreshold = std::clamp(ParseDouble(val, cfg.keying.lightMedianThreshold), 0.2, 0.95);
            else if (key == "focused_bg_opacity") { cfg.keying.focusedBgOpacity = std::clamp(ParseDouble(val, cfg.keying.focusedBgOpacity), 0.0, 1.0); cfg.focused.bgOpacity = cfg.keying.focusedBgOpacity; }
            else if (key == "focused_light_bg_opacity") { cfg.keying.focusedLightBgOpacity = std::clamp(ParseDouble(val, cfg.keying.focusedLightBgOpacity), 0.0, 1.0); cfg.focused.lightBgOpacity = cfg.keying.focusedLightBgOpacity; }
            else if (key == "focused_text_opacity") { cfg.keying.focusedTextOpacity = std::clamp(ParseDouble(val, cfg.keying.focusedTextOpacity), 0.0, 1.0); cfg.focused.textOpacity = cfg.keying.focusedTextOpacity; }
            else if (key == "unfocused_bg_opacity") { cfg.keying.unfocusedBgOpacity = std::clamp(ParseDouble(val, cfg.keying.unfocusedBgOpacity), 0.0, 1.0); cfg.unfocused.bgOpacity = cfg.keying.unfocusedBgOpacity; }
            else if (key == "unfocused_light_bg_opacity") { cfg.keying.unfocusedLightBgOpacity = std::clamp(ParseDouble(val, cfg.keying.unfocusedLightBgOpacity), 0.0, 1.0); cfg.unfocused.lightBgOpacity = cfg.keying.unfocusedLightBgOpacity; }
            else if (key == "unfocused_text_opacity") { cfg.keying.unfocusedTextOpacity = std::clamp(ParseDouble(val, cfg.keying.unfocusedTextOpacity), 0.0, 1.0); cfg.unfocused.textOpacity = cfg.keying.unfocusedTextOpacity; }
            else cfg.warnings.push_back("Line " + std::to_string(lineNo) + ": unknown keying key '" + key + "'");
        }
        else if (sec == Section::Wallpaper)
        {
            if (key == "source") cfg.wallpaper.source = ToLowerAscii(Unquote(val));
            else if (key == "file") cfg.wallpaper.file = Unquote(val);
            else if (key == "live_fps") cfg.wallpaper.liveFps = std::clamp(ParseInt(val, cfg.wallpaper.liveFps), 5, 60);
            else if (key == "blur_radius") cfg.wallpaper.blurRadius = std::clamp(ParseInt(val, cfg.wallpaper.blurRadius), 4, 60);
            else if (key == "saturation") cfg.wallpaper.saturation = std::clamp(ParseDouble(val, cfg.wallpaper.saturation), 0.0, 3.0);
            else if (key == "dark_brightness") cfg.wallpaper.darkBrightness = std::clamp(ParseDouble(val, cfg.wallpaper.darkBrightness), 0.30, 2.00);
            else if (key == "light_brightness") cfg.wallpaper.lightBrightness = std::clamp(ParseDouble(val, cfg.wallpaper.lightBrightness), 0.30, 2.00);
            else if (key == "brightness")
            {
                // Legacy single value (pre dark/light split): applied to both surfaces.
                double b = std::clamp(ParseDouble(val, cfg.wallpaper.darkBrightness), 0.30, 2.00);
                cfg.wallpaper.darkBrightness = b;
                cfg.wallpaper.lightBrightness = b;
            }
            else if (key == "dark_max_luma" || key == "max_luma") cfg.wallpaper.darkMaxLuma = std::clamp(ParseDouble(val, cfg.wallpaper.darkMaxLuma), 0.05, 0.9);
            else if (key == "dark_base_color" || key == "base_color") cfg.wallpaper.darkBaseColor = ParseColor(val, cfg.wallpaper.darkBaseColor);
            else if (key == "dark_base_mix" || key == "base_mix") cfg.wallpaper.darkBaseMix = std::clamp(ParseDouble(val, cfg.wallpaper.darkBaseMix), 0.0, 1.0);
            else if (key == "light_base_color") cfg.wallpaper.lightBaseColor = ParseColor(val, cfg.wallpaper.lightBaseColor);
            else if (key == "light_base_mix") cfg.wallpaper.lightBaseMix = std::clamp(ParseDouble(val, cfg.wallpaper.lightBaseMix), 0.0, 1.0);
            else if (key == "light_clear_base_color") cfg.wallpaper.lightClearColor = ParseColor(val, cfg.wallpaper.lightClearColor);
            else if (key == "light_clear_base_mix") cfg.wallpaper.lightClearMix = std::clamp(ParseDouble(val, cfg.wallpaper.lightClearMix), 0.0, 0.85);
            else cfg.warnings.push_back("Line " + std::to_string(lineNo) + ": unknown wallpaper key '" + key + "'");
        }
        else if (sec == Section::DefaultSec)
        {
            if (key == "focused" && val.empty()) sub = Sub::DefFocused;
            else if (key == "unfocused" && val.empty()) sub = Sub::DefUnfocused;
            else if (sub == Sub::DefFocused)
            {
                if (!ApplyStyleKey(cfg.focused, key, val))
                    cfg.warnings.push_back("Line " + std::to_string(lineNo) + ": unknown default.focused key '" + key + "'");
            }
            else if (sub == Sub::DefUnfocused)
            {
                if (!ApplyStyleKey(cfg.unfocused, key, val))
                    cfg.warnings.push_back("Line " + std::to_string(lineNo) + ": unknown default.unfocused key '" + key + "'");
            }
        }
        else if (sec == Section::Ignore)
        {
            if (key == "classes")
            {
                sub = Sub::IgnClasses;
                if (!val.empty())
                {
                    if (!clearedIgnClasses) { cfg.ignoreClasses.clear(); clearedIgnClasses = true; }
                    AppendInlineOrSingle(cfg.ignoreClasses, val);
                }
            }
            else if (key == "processes")
            {
                sub = Sub::IgnProcs;
                if (!val.empty())
                {
                    if (!clearedIgnProcs) { cfg.ignoreProcesses.clear(); clearedIgnProcs = true; }
                    AppendInlineOrSingle(cfg.ignoreProcesses, val);
                }
            }
        }
    }

    if (cfg.keying.darkHigh <= cfg.keying.darkLow)
    {
        cfg.keying.darkHigh = (std::min)(1.0, cfg.keying.darkLow + 0.12);
    }
    if (cfg.keying.lightHigh <= cfg.keying.lightLow)
    {
        cfg.keying.lightHigh = (std::min)(1.0, cfg.keying.lightLow + 0.12);
    }

    if (loadedVersion < 2)
    {
        // Migrate legacy v1 (inverted-luminance keying) Light-mode values to the v2 uniform-blend model.
        if (cfg.focused.lightBgOpacity < 0.35)
        {
            cfg.focused.lightBgOpacity = 0.68;
            cfg.keying.focusedLightBgOpacity = 0.68;
            cfg.unfocused.lightBgOpacity = 0.64;
            cfg.keying.unfocusedLightBgOpacity = 0.64;
        }
        if (cfg.wallpaper.lightBaseColor.r > 200 && cfg.wallpaper.lightBaseColor.g > 200 && cfg.wallpaper.lightBaseColor.b > 200)
        {
            cfg.wallpaper.lightBaseColor = { 30, 35, 46 };
            cfg.wallpaper.lightBaseMix = 0.35;
            cfg.focused.lightGlassColor = { 10, 16, 32 };
            cfg.unfocused.lightGlassColor = { 10, 16, 32 };
            cfg.focused.tintOpacity = 0.14;
            cfg.unfocused.tintOpacity = 0.20;
            cfg.wallpaper.blurRadius = 16;
            cfg.wallpaper.saturation = 1.56;
        }
        cfg.configVersion = 2;
    }
    return cfg;
}

bool AppConfig::IsIgnored(const std::string& proc, const std::string& cls) const
{
    if (ListMatches(ignoreClasses, cls)) return true;
    if (ListMatches(ignoreProcesses, proc)) return true;
    return false;
}

const AppRule* AppConfig::MatchRule(const std::string& proc, const std::string& cls, const std::string& title) const
{
    for (const auto& rule : rules)
    {
        if (rule.Matches(proc, cls, title)) return &rule;
    }
    return nullptr;
}

ResolvedRulePolicy AppConfig::ResolveWindow(const std::string& proc, const std::string& cls, const std::string& title) const
{
    ResolvedRulePolicy p;
    p.mode = mode;
    p.theme = keying.theme;
    p.focused = focused;
    p.unfocused = unfocused;

    if (const AppRule* r = MatchRule(proc, cls, title))
    {
        p.ruleName = r->name;
        if (r->hasMode) p.mode = r->mode;
        if (r->hasTheme) p.theme = r->theme;
        if (r->hasFocused) p.focused = r->focused;
        if (r->hasUnfocused) p.unfocused = r->unfocused;
    }
    return p;
}
} // namespace tw
