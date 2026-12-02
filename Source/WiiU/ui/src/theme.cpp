// Palette definitions for the Wii U UI theme.
#include "rmg_ui/theme.hpp"

namespace rmg_ui {
namespace {

Color rgb(int r, int g, int b) {
    return Color{static_cast<float>(r) / 255.0f, static_cast<float>(g) / 255.0f, static_cast<float>(b) / 255.0f, 1.0f};
}

}  // namespace

Palette paletteFor(AccentTheme accent) {
    Palette p{};
    p.background = rgb(27, 28, 34);       // Charcoal console base.
    p.surface = rgb(38, 40, 49);
    p.surfaceRaised = rgb(56, 59, 72);
    p.outline = rgb(112, 117, 132);      // About 3.2:1 on surface, meets the 3:1 non-text rule.
    p.text = rgb(244, 245, 247);          // Roughly 14:1 on surface.
    p.textMuted = rgb(184, 188, 200);     // Roughly 8:1 on surface.
    p.focus = rgb(255, 255, 255);
    p.n64Red = rgb(220, 38, 38);
    p.n64Blue = rgb(37, 99, 235);
    p.n64Green = rgb(34, 197, 94);
    p.n64Yellow = rgb(250, 204, 21);
    p.danger = rgb(248, 113, 113);
    p.scrim = Color{0.0f, 0.0f, 0.0f, 0.62f};
    switch (accent) {
        case AccentTheme::kGrape:
            p.accent = rgb(123, 79, 209);
            p.accentValue = rgb(178, 153, 228);  // 4.5:1 on surfaceRaised.
            p.accentText = rgb(255, 255, 255);  // White on grape is about 5.6:1.
            break;
        case AccentTheme::kJungle:
            p.accent = rgb(46, 158, 91);
            p.accentValue = rgb(98, 182, 132);  // 4.5:1 on surfaceRaised.
            p.accentText = rgb(11, 15, 20);
            break;
        case AccentTheme::kIce:
            p.accent = rgb(110, 195, 232);
            p.accentValue = rgb(110, 195, 232);  // 5.6:1 on surfaceRaised.
            p.accentText = rgb(11, 15, 20);
            break;
        case AccentTheme::kFire:
        case AccentTheme::kCount:
            p.accent = rgb(240, 129, 58);
            p.accentValue = rgb(241, 139, 74);  // 4.5:1 on surfaceRaised.
            p.accentText = rgb(11, 15, 20);
            break;
    }
    return p;
}

const char *accentName(AccentTheme accent) {
    switch (accent) {
        case AccentTheme::kGrape:
            return "Grape";
        case AccentTheme::kJungle:
            return "Jungle";
        case AccentTheme::kIce:
            return "Ice";
        case AccentTheme::kFire:
        case AccentTheme::kCount:
            return "Fire";
    }
    return "Grape";
}

}  // namespace rmg_ui
