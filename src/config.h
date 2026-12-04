#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace tw
{
struct ColorRgb
{
    uint8_t r = 10;
    uint8_t g = 16;
    uint8_t b = 32;

    bool operator==(const ColorRgb& o) const { return r == o.r && g == o.g && b == o.b; }
    bool operator!=(const ColorRgb& o) const { return !(*this == o); }
};

enum class GlassMode
{
    Hybrid = 0,     // Dark -> dwm_shared front keying, Light -> light-frosted behind
    DwmShared = 1,  // Front overlay with Luminance->Alpha keying
    Behind = 2,     // Behind frosted pane + WS_EX_LAYERED on target
};

enum class ThemePolicy
{
    Auto = 0,
    Dark = 1,
    Light = 2,
    System = 3,
};

struct GlassStyle
{
    ColorRgb glassColor{ 10, 16, 32 };
    ColorRgb lightGlassColor{ 10, 16, 32 };
    double tintOpacity = 0.14;
    int sheenAlpha = 0;
    double bgOpacity = 0.18;
    double lightBgOpacity = 0.68;
    double lightClearBgOpacity = 0.28; // light_clear mode: how much of the white background is kept
    double textOpacity = 1.00;
    int behindOpacity = 172;
    int lightBehindOpacity = 172;
};

struct KeyingConfig
{
    ThemePolicy theme = ThemePolicy::Auto;
    // Light windows: true = luminance keying (white bg see-through, dark text kept, like dark mode)
    //                false = legacy uniform opacity blend
    bool lightClear = true;
    double darkLow = 0.16;
    double darkHigh = 0.28;
    double lightLow = 0.78;
    double lightHigh = 0.98;
    double lightMedianThreshold = 0.55;
    double focusedBgOpacity = 0.18;
    double focusedLightBgOpacity = 0.68;
    double focusedTextOpacity = 1.00;
    double unfocusedBgOpacity = 0.14;
    double unfocusedLightBgOpacity = 0.64;
    double unfocusedTextOpacity = 0.96;
};

struct WallpaperConfig
{
    std::string source = "auto"; // auto | static | file
    std::string file;
    int liveFps = 30;
    int blurRadius = 16;
    double saturation = 1.56;
    // Glass backdrop brightness gain per surface, 0.30~2.00 (1.00 = unchanged).
    // Dark and light panes render from separate wallpaper surfaces, so each has its own value.
    double darkBrightness = 0.53;
    double lightBrightness = 1.00;
    double darkMaxLuma = 0.30;
    ColorRgb darkBaseColor{ 30, 35, 46 };
    double darkBaseMix = 0.35;
    ColorRgb lightBaseColor{ 30, 35, 46 };
    double lightBaseMix = 0.35;
    // Bright frosted backdrop used for light windows when keying.light_clear is on
    ColorRgb lightClearColor{ 242, 246, 251 };
    double lightClearMix = 0.45;
    // Runtime only (not serialized): mirrors keying.lightClear so the engine knows which light backdrop to render
    bool lightClearActive = true;
};

struct AppRule
{
    std::string name;
    bool enabled = true;
    std::vector<std::string> processes;
    std::vector<std::string> classes;
    std::vector<std::string> titles;

    bool hasMode = false;
    GlassMode mode = GlassMode::Hybrid;

    bool hasTheme = false;
    ThemePolicy theme = ThemePolicy::Auto;

    bool hasFocused = false;
    GlassStyle focused;

    bool hasUnfocused = false;
    GlassStyle unfocused;

    bool Matches(const std::string& proc, const std::string& cls, const std::string& title) const;
};

struct ResolvedRulePolicy
{
    GlassMode mode = GlassMode::Hybrid;
    ThemePolicy theme = ThemePolicy::Auto;
    GlassStyle focused;
    GlassStyle unfocused;
    std::string ruleName;
};

struct AppConfig
{
    std::wstring path;

    int pollIntervalMs = 250;
    int frameIntervalMs = 16;
    int minWidth = 120;
    int minHeight = 80;
    bool applyToDialogs = true;
    bool ignoreFullscreen = true;
    bool startPaused = false;
    bool debugLog = false;

    int configVersion = 2;
    GlassMode mode = GlassMode::Hybrid;
    float cornerRadiusDip = 8.0f;
    int edgeBleed = 0;

    KeyingConfig keying;
    WallpaperConfig wallpaper;
    GlassStyle focused;
    GlassStyle unfocused;

    std::vector<std::string> ignoreClasses;
    std::vector<std::string> ignoreProcesses;
    std::vector<AppRule> rules;
    std::vector<std::string> warnings;

    static AppConfig Default();
    static AppConfig Load(const std::wstring& path);
    bool IsIgnored(const std::string& proc, const std::string& cls) const;
    const AppRule* MatchRule(const std::string& proc, const std::string& cls, const std::string& title) const;
    ResolvedRulePolicy ResolveWindow(const std::string& proc, const std::string& cls, const std::string& title) const;
};

const char* GlassModeToString(GlassMode m);
const char* ThemePolicyToString(ThemePolicy t);
bool ResolveSchemeIsLight(ThemePolicy policy);
void ApplyDarkThemePreset(AppConfig& cfg);
void ApplyLightThemePreset(AppConfig& cfg);
void ApplyThemeSchemePreset(AppConfig& cfg, ThemePolicy policy);
} // namespace tw
