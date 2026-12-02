// Splash, main menu and credits screens, plus the shared backdrop and logo.
#include <algorithm>
#include <cmath>

#include "rmg_ui/app.hpp"
#include "rmg_ui/shapes.hpp"

namespace rmg_ui {
namespace {

Color shade(const Color &c, float k) { return Color{c.r * k, c.g * k, c.b * k, c.a}; }

// Shared layout for the main menu column.
constexpr float kMenuX = 640.0f;
constexpr float kMenuY = 190.0f;
constexpr float kMenuW = 560.0f;
constexpr float kMenuRowH = 72.0f;
constexpr float kMenuGap = 16.0f;

class SplashScreen final : public Screen {
  public:
    SplashScreen() : Screen(ScreenId::kSplash) {}

    void build(App &app) override {
        (void)app;
        clearWidgets();
    }

    void onUpdate(App &app, float dt) override {
        elapsed_ += dt;
        if (!done_ && elapsed_ >= duration(app)) finish(app);
    }

    bool onButton(App &app, uint32_t pressed) override {
        if (pressed == 0) return false;
        finish(app);
        return true;
    }

    bool onTouch(App &app, float x, float y) override {
        (void)x;
        (void)y;
        finish(app);
        return true;
    }

    void drawExtras(const DrawContext &ctx) const override {
        const float fadeIn = std::min(1.0f, elapsed_ / 0.5f);
        const float fadeOut = done_ ? 0.0f : 1.0f;
        const float a = fadeIn * (fadeOut > 0.0f ? 1.0f : 0.0f) * ctx.alpha;
        const float spin = ctx.reducedMotion ? 0.6f : elapsed_ * 1.4f;
        drawFacetLogo(DrawContext{ctx.gl, ctx.text, ctx.palette, ctx.time, a, ctx.reducedMotion}, kCanvasWidth * 0.5f,
                      290.0f, 120.0f, spin);
        ctx.text.draw(kFaceTitle, kCanvasWidth * 0.5f, 462.0f, "RMG WII U", withAlpha(ctx.palette.text, a),
                      TextAlign::kCenter);
        ctx.text.draw(kFaceLabel, kCanvasWidth * 0.5f, 512.0f, "Rosalie's Mupen GUI", withAlpha(ctx.palette.textMuted, a),
                      TextAlign::kCenter);
    }

  private:
    float duration(App &app) const { return app.reducedMotion() ? 1.2f : 3.0f; }
    void finish(App &app) {
        done_ = true;
        app.replaceWith(ScreenId::kMainMenu);
    }
    float elapsed_ = 0.0f;
    bool done_ = false;
};

class MainMenuScreen final : public Screen {
  public:
    MainMenuScreen() : Screen(ScreenId::kMainMenu) {}

    void build(App &app) override {
        clearWidgets();
        const Palette &p = app.palette();
        struct Entry {
            const char *label;
            Color stripe;
            int index;
        };
        const Entry entries[] = {
            {"Choose Game", p.n64Red, 0},
            {"Game Settings", p.n64Blue, 1},
            {"Settings", p.n64Green, 2},
            {"Credits", p.n64Yellow, 3},
            {"Exit", p.accent, 4},
        };
        for (const Entry &e : entries) {
            const int index = e.index;
            auto row = std::make_unique<ActionRow>(e.label, e.stripe, [this, index]() { activate(index); });
            row->bounds = {kMenuX, kMenuY + static_cast<float>(index) * (kMenuRowH + kMenuGap), kMenuW, kMenuRowH};
            add(std::move(row));
        }
    }

    void drawExtras(const DrawContext &ctx) const override {
        drawFacetLogo(ctx, 300.0f, 320.0f, 130.0f, ctx.reducedMotion ? 0.4f : ctx.time * 0.6f);
        ctx.text.draw(kFaceTitle, 300.0f, 500.0f, "RMG", withAlpha(ctx.palette.text, ctx.alpha), TextAlign::kCenter);
        ctx.text.draw(kFaceLabel, 300.0f, 548.0f, "Wii U", withAlpha(ctx.palette.textMuted, ctx.alpha),
                      TextAlign::kCenter);
        drawChrome(ctx, "Main Menu", "Nintendo 64 emulation for the Wii U", "Up/Down Move   A Select   B Back");
    }

  private:
    void activate(int index) {
        App &a = app();
        switch (index) {
            case 0:
                a.open(ScreenId::kBrowser);
                break;
            case 1:
                a.open(ScreenId::kSettings, 100);  // 100 + tab: game-scoped settings.
                break;
            case 2:
                a.open(ScreenId::kSettings, 0);
                break;
            case 3:
                a.open(ScreenId::kCredits);
                break;
            default:
                a.showConfirm("Exit RMG?", "Quit RMG Wii U and return to the Wii U menu.", "Exit", [&a]() {
                    a.host().onExit();
                });
                break;
        }
    }
};

class CreditsScreen final : public Screen {
  public:
    CreditsScreen() : Screen(ScreenId::kCredits) {}

    void build(App &app) override {
        (void)app;
        clearWidgets();
    }

    void drawExtras(const DrawContext &ctx) const override {
        drawChrome(ctx, "Credits", "Who made this", "B Back");
        const char *lines[] = {
            "Rosalie's Mupen GUI (RMG) by Rosalie241",
            "mupen64plus core and plugins by the mupen64plus team",
            "GLideN64 video plugin by the GLideN64 authors",
            "Wii U (Aroma) port and UI: this build",
            "Fonts: Rubik and Press Start 2P, SIL Open Font License 1.1",
            "Theme inspired by the Nintendo 64 console. No official artwork is used.",
        };
        float y = 190.0f;
        for (const char *line : lines) {
            ctx.text.draw(kFaceBody, kSafeX, y, line, withAlpha(ctx.palette.text, ctx.alpha));
            y += 60.0f;
        }
    }
};

}  // namespace

void drawBackdrop(const DrawContext &ctx) {
    fillRect(ctx.gl, Rect{0.0f, 0.0f, kCanvasWidth, kCanvasHeight}, withAlpha(ctx.palette.background, ctx.alpha));
    // Low-contrast faceted triangles that drift slowly (static when reduced motion is on).
    const Color colors[4] = {ctx.palette.n64Red, ctx.palette.n64Blue, ctx.palette.n64Green, ctx.palette.n64Yellow};
    for (int i = 0; i < 14; ++i) {
        const float fi = static_cast<float>(i);
        const float drift = ctx.reducedMotion ? 0.0f : std::sin(ctx.time * 0.15f + fi) * 22.0f;
        const float x = std::fmod(fi * 233.0f + drift + 1280.0f, 1280.0f);
        const float y = std::fmod(fi * 151.0f, 720.0f);
        const float w = 180.0f + 40.0f * std::fmod(fi, 3.0f);
        const float h = 150.0f;
        ctx.gl.drawTriangle(x, y, x + w, y + h * 0.25f, x + w * 0.35f, y + h,
                            withAlpha(colors[i % 4], 0.05f * ctx.alpha));
    }
}

void drawFacetLogo(const DrawContext &ctx, float cx, float cy, float r, float spin) {
    // Six facets around a center. Their width squeezes with the spin, so the shape reads as a turning gem.
    const float sx = 0.35f + 0.65f * std::fabs(std::cos(spin));
    const Color colors[6] = {ctx.palette.n64Red,   ctx.palette.n64Blue,  ctx.palette.n64Green,
                             ctx.palette.n64Yellow, ctx.palette.n64Red,  ctx.palette.n64Blue};
    const float step = 3.14159265f / 3.0f;
    for (int i = 0; i < 6; ++i) {
        const float a0 = step * static_cast<float>(i);
        const float a1 = a0 + step;
        const float facing = 0.5f + 0.5f * std::cos(a0 + spin);
        const float k = 0.45f + 0.55f * facing;
        const float x0 = cx + r * sx * std::cos(a0);
        const float y0 = cy + r * std::sin(a0);
        const float x1 = cx + r * sx * std::cos(a1);
        const float y1 = cy + r * std::sin(a1);
        ctx.gl.drawTriangle(cx, cy, x0, y0, x1, y1, withAlpha(shade(colors[i], k), ctx.alpha));
    }
    fillCircle(ctx.gl, cx, cy, r * 0.12f, withAlpha(ctx.palette.text, 0.9f * ctx.alpha), 12);
}

std::unique_ptr<Screen> makeSplashScreen() { return std::make_unique<SplashScreen>(); }
std::unique_ptr<Screen> makeMainMenuScreen() { return std::make_unique<MainMenuScreen>(); }
std::unique_ptr<Screen> makeCreditsScreen() { return std::make_unique<CreditsScreen>(); }

}  // namespace rmg_ui
