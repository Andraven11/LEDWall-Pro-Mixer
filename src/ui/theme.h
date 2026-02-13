#pragma once

#include <QString>
#include <QColor>

namespace ui {

/**
 * @brief Modern dark theme colors and stylesheet for LEDWall Pro Mixer.
 *
 * Consistent color palette inspired by professional video mixing UIs
 * (vMix, OBS, Resolume) with a modern dark aesthetic.
 */
namespace Theme {

// ── Primary palette ──────────────────────────────────────────────
inline constexpr const char* BgDarkest    = "#0d0d0d";
inline constexpr const char* BgDark       = "#1a1a1a";
inline constexpr const char* BgMedium     = "#242424";
inline constexpr const char* BgPanel      = "#2a2a2a";
inline constexpr const char* BgCard       = "#303030";
inline constexpr const char* BgHover      = "#3a3a3a";
inline constexpr const char* BgSelected   = "#404040";

// ── Text ─────────────────────────────────────────────────────────
inline constexpr const char* TextPrimary  = "#e0e0e0";
inline constexpr const char* TextSecondary= "#999999";
inline constexpr const char* TextMuted    = "#666666";
inline constexpr const char* TextDisabled = "#444444";

// ── Accents ──────────────────────────────────────────────────────
inline constexpr const char* AccentBlue   = "#2196F3";
inline constexpr const char* AccentRed    = "#f44336";
inline constexpr const char* AccentGreen  = "#4CAF50";
inline constexpr const char* AccentYellow = "#FFC107";
inline constexpr const char* AccentOrange = "#FF9800";

// ── Border ───────────────────────────────────────────────────────
inline constexpr const char* BorderDark   = "#1a1a1a";
inline constexpr const char* BorderMedium = "#3a3a3a";
inline constexpr const char* BorderLight  = "#4a4a4a";

// ── Preview/Program borders ──────────────────────────────────────
inline constexpr const char* PreviewBorder= "#4CAF50";  // Green for Preview
inline constexpr const char* ProgramBorder= "#f44336";  // Red for Program

// ── Audio meter colors ───────────────────────────────────────────
inline constexpr const char* AudioGreen   = "#4CAF50";
inline constexpr const char* AudioYellow  = "#FFC107";
inline constexpr const char* AudioRed     = "#f44336";

// ── Fixed dimensions ─────────────────────────────────────────────
inline constexpr int InputThumbWidth  = 192;
inline constexpr int InputThumbHeight = 108;
inline constexpr int AudioFaderWidth  = 40;
inline constexpr int AudioFaderHeight = 200;
inline constexpr int TransitionBarWidth = 120;

/**
 * @brief Returns the complete application QSS stylesheet.
 */
QString globalStylesheet();

} // namespace Theme

} // namespace ui
