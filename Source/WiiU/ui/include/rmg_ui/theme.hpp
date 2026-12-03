// Design tokens: palette, accent themes, spacing, type sizes and motion durations.
#ifndef RMG_UI_THEME_HPP
#define RMG_UI_THEME_HPP

#include "rmg_ui/geometry.hpp"

namespace rmg_ui {

// Logical canvas. Every layout is authored on this grid and stretched to the real framebuffer.
inline constexpr float kCanvasWidth = 1280.0f;
inline constexpr float kCanvasHeight = 720.0f;

// Safe margins for TV overscan.
inline constexpr float kSafeX = 64.0f;
inline constexpr float kSafeY = 40.0f;

// Selectable accent themes, modeled on the N64 controller shell colors.
enum class AccentTheme : int {
    kGrape = 0,  // Funtastic grape purple.
    kJungle = 1,  // Jungle green.
    kIce = 2,     // Ice blue.
    kFire = 3,    // Fire orange.
    kCount = 4,
};

// Color roles. Widgets reference roles, never raw hex values.
struct Palette {
    Color background;     // Charcoal console base.
    Color surface;        // Panels and list rows.
    Color surfaceRaised;  // Focused or selected row fill.
    Color outline;        // Hairline borders.
    Color text;           // Primary text, at least 4.5:1 on surface.
    Color textMuted;      // Secondary text, at least 4.5:1 on surface.
    Color focus;          // Focus ring, at least 3:1 against surface.
    Color accent;         // Accent fill for focused controls and progress.
    Color accentValue;    // Accent used as text (option values): at least 4.5:1 on surfaceRaised.
    Color accentText;     // Text drawn on top of accent.
    Color n64Red;
    Color n64Blue;
    Color n64Green;
    Color n64Yellow;
    Color danger;
    Color scrim;          // Dimming behind modal layers.
};

// Motion durations in seconds. The reduced-motion setting maps every duration to zero.
struct MotionTokens {
    float fast = 0.12f;  // Focus and hover transitions.
    float base = 0.22f;  // Screen and dialog transitions.
    float slow = 0.40f;  // Toasts and splash fades.
};

// Returns the palette for an accent theme.
Palette paletteFor(AccentTheme accent);

// Returns the display name of an accent theme (English, ASCII).
const char *accentName(AccentTheme accent);

}  // namespace rmg_ui

#endif  // RMG_UI_THEME_HPP
