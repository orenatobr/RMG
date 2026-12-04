// Settings (Video, Audio, Input, Menu tabs), the per-player controls mapping screen, and the controller diagram.
#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

#include "rmg_ui/app.hpp"
#include "rmg_ui/input.hpp"
#include "rmg_ui/shapes.hpp"

namespace rmg_ui {
namespace {

// WCAG relative luminance and contrast ratio, used to pick a readable label color on each button.
float channelLinear(float c) { return c <= 0.03928f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }

float relativeLuminance(const Color &c) {
    return 0.2126f * channelLinear(c.r) + 0.7152f * channelLinear(c.g) + 0.0722f * channelLinear(c.b);
}

float contrastRatio(const Color &a, const Color &b) {
    float hi = relativeLuminance(a);
    float lo = relativeLuminance(b);
    if (hi < lo) std::swap(hi, lo);
    return (hi + 0.05f) / (lo + 0.05f);
}

constexpr float kRowX = kSafeX;
constexpr float kRowW = kCanvasWidth - 2.0f * kSafeX;
constexpr float kRowH = 72.0f;
constexpr float kRowGap = 12.0f;
constexpr float kRowsY = 214.0f;

// Physical button names used in the controls mapping (values stored in settings).
const char *const kPhysicalNames[kButtonCount] = {"A",  "B",     "X",    "Y",     "L",     "R",
                                                  "START", "SELECT", "UP", "DOWN", "LEFT", "RIGHT"};

int physicalIndexFromBit(uint32_t bit) {
    for (int i = 0; i < kButtonCount; ++i) {
        if ((1u << i) == bit) return i;
    }
    return 0;
}

// N64 controls the mapping screen binds, in display order.
const char *const kN64Controls[10] = {"A", "B", "Start", "Z", "L", "R", "C-Up", "C-Down", "C-Left", "C-Right"};
// Default physical button for each N64 control (index into kPhysicalNames).
const int kDefaultPhysical[10] = {0, 1, 6, 7, 4, 5, 3, 2, 10, 11};

std::string controlKey(int player, int control) {
    return "input.p" + std::to_string(player + 1) + "." + kN64Controls[control];
}

std::string physicalFor(const SettingsStore &store, int player, int control) {
    return store.getString(controlKey(player, control), kPhysicalNames[kDefaultPhysical[control]]);
}

// Settings screen with four tabs. Game-scoped mode (arg >= 100) only changes the title.
class SettingsScreen final : public Screen {
  public:
    explicit SettingsScreen(int arg)
        : Screen(ScreenId::kSettings), gameMode_(arg >= 100), tab_(std::clamp(arg >= 100 ? arg - 100 : arg, 0, 3)) {}

    void build(App &app) override {
        clearWidgets();
        auto tabs = std::make_unique<TabBar>(std::vector<std::string>{"Video", "Audio", "Input", "Menu"}, tab_,
                                             [this](int tab) {
                                                 pendingTab_ = tab;
                                                 hasPendingTab_ = true;
                                             });
        tabs_ = tabs.get();
        tabs->bounds = {kSafeX, 136.0f, kRowW, 56.0f};
        add(std::move(tabs));
        buildRows(app);
    }

    void onUpdate(App &app, float dt) override {
        (void)dt;
        if (!hasPendingTab_) return;
        hasPendingTab_ = false;
        tab_ = pendingTab_;
        tabs_->setCurrent(tab_);
        buildRows(app);
    }

    bool onPage(App &app, int dir) override {
        (void)app;
        tabs_->setCurrent(std::clamp(tab_ + dir, 0, 3));
        return true;
    }

    void drawExtras(const DrawContext &ctx) const override {
        const std::string title = gameMode_ ? "Game Settings" : "Settings";
        const std::string sub = gameMode_ ? "Applies to every game until per-game profiles exist."
                                          : "Changes are saved as soon as you make them.";
        drawChrome(ctx, title, sub, "Up/Down Move   Left/Right Change   A Select   B Back   L/R Tab");
    }

  private:
    void buildRows(App &app) {
        widgets_.resize(1);  // Keep the tab bar.
        const Palette &p = app.palette();
        SettingsStore &s = app.settings();
        int row = 0;
        auto place = [&](std::unique_ptr<Widget> w) {
            w->bounds = {kRowX, kRowsY + static_cast<float>(row) * (kRowH + kRowGap), kRowW, kRowH};
            ++row;
            add(std::move(w));
        };
        switch (tab_) {
            case 0: {
                static const char *const kAspects[] = {"4:3", "16:9", "Stretch"};
                const std::string aspect = s.getString(settings_keys::kVideoAspect, "4:3");
                const int aspectIndex = aspect == "16:9" ? 1 : (aspect == "stretch" ? 2 : 0);
                place(std::make_unique<OptionRow>("Aspect ratio", std::vector<std::string>(kAspects, kAspects + 3),
                                                  aspectIndex, [&app](int i) {
                                                      const char *values[] = {"4:3", "16:9", "stretch"};
                                                      app.settings().setString(settings_keys::kVideoAspect, values[i]);
                                                  }));
                place(std::make_unique<OptionRow>("Bilinear filter", OnOff(), s.getBool(settings_keys::kVideoBilinear, false) ? 1 : 0,
                                                  [&app](int i) { app.settings().setBool(settings_keys::kVideoBilinear, i == 1); }));
                place(std::make_unique<SliderRow>("Internal resolution", 1, 4, 1,
                                                  s.getInt(settings_keys::kVideoResolution, 1), "x", [&app](int v) {
                                                      app.settings().setInt(settings_keys::kVideoResolution, v);
                                                  }));
                place(std::make_unique<OptionRow>("VSync", OnOff(), s.getBool(settings_keys::kVideoVsync, true) ? 1 : 0,
                                                  [&app](int i) { app.settings().setBool(settings_keys::kVideoVsync, i == 1); }));
                // Off selects GLideN64's fast shaders, a fallback while the console itself is untested.
                place(std::make_unique<OptionRow>(
                    "Accurate textures", OnOff(), s.getBool(settings_keys::kVideoAccurateTextures, true) ? 1 : 0,
                    [&app](int i) { app.settings().setBool(settings_keys::kVideoAccurateTextures, i == 1); }));
                break;
            }
            case 1: {
                place(std::make_unique<SliderRow>("Volume", 0, 100, 5, s.getInt(settings_keys::kAudioVolume, 80), "%",
                                                  [&app](int v) { app.settings().setInt(settings_keys::kAudioVolume, v); }));
                place(std::make_unique<OptionRow>("Mute", OnOff(), s.getBool(settings_keys::kAudioMute, false) ? 1 : 0,
                                                  [&app](int i) { app.settings().setBool(settings_keys::kAudioMute, i == 1); }));
                break;
            }
            case 2: {
                auto mapping = std::make_unique<ActionRow>("Button mapping", p.n64Green, [&app]() {
                    app.open(ScreenId::kControls, 0);
                });
                mapping->setRightText("Player 1");
                place(std::move(mapping));
                place(std::make_unique<OptionRow>("Rumble Pak", OnOff(), s.getBool(settings_keys::kInputRumble, true) ? 1 : 0,
                                                  [&app](int i) { app.settings().setBool(settings_keys::kInputRumble, i == 1); }));
                place(std::make_unique<SliderRow>("Stick deadzone", 0, 50, 5, s.getInt(settings_keys::kInputDeadzone, 10), "%",
                                                  [&app](int v) { app.settings().setInt(settings_keys::kInputDeadzone, v); }));
                break;
            }
            default: {
                static const char *const kAccents[] = {"Grape", "Jungle", "Ice", "Fire"};
                place(std::make_unique<OptionRow>("Accent color", std::vector<std::string>(kAccents, kAccents + 4),
                                                  static_cast<int>(app.accent()), [&app](int i) {
                                                      app.setAccent(static_cast<AccentTheme>(i));
                                                  }));
                place(std::make_unique<OptionRow>("Menu sounds", OnOff(), s.getBool(settings_keys::kMenuSound, true) ? 1 : 0,
                                                  [&app](int i) { app.settings().setBool(settings_keys::kMenuSound, i == 1); }));
                place(std::make_unique<OptionRow>("Reduced motion", OnOff(), app.reducedMotion() ? 1 : 0, [&app](int i) {
                    app.settings().setBool(settings_keys::kMenuReducedMotion, i == 1);
                    app.setReducedMotion(i == 1);
                }));
                break;
            }
        }
        focusFirst();
        if (focus_ == 0) focus_ = widgets_.size() > 1 ? 1 : 0;
    }

    static std::vector<std::string> OnOff() { return {"Off", "On"}; }

    bool gameMode_;
    int tab_;
    int pendingTab_ = 0;
    bool hasPendingTab_ = false;
    TabBar *tabs_ = nullptr;
};

// Maps one N64 control per row to a physical GamePad button. A opens a capture dialog.
class ControlsScreen final : public Screen {
  public:
    explicit ControlsScreen(int player)
        : Screen(ScreenId::kControls), player_(std::clamp(player, 0, 3)) {}

    void build(App &app) override {
        clearWidgets();
        auto tabs = std::make_unique<TabBar>(std::vector<std::string>{"P1", "P2", "P3", "P4"}, player_,
                                             [this](int player) {
                                                 pendingPlayer_ = player;
                                                 hasPendingPlayer_ = true;
                                             });
        tabs_ = tabs.get();
        tabs->bounds = {640.0f, 136.0f, kCanvasWidth - kSafeX - 640.0f, 56.0f};
        add(std::move(tabs));
        buildRows(app);
    }

    void onUpdate(App &app, float dt) override {
        (void)dt;
        if (!hasPendingPlayer_) return;
        hasPendingPlayer_ = false;
        player_ = pendingPlayer_;
        tabs_->setCurrent(player_);
        buildRows(app);
    }

    bool onPage(App &app, int dir) override {
        (void)app;
        tabs_->setCurrent(std::clamp(player_ + dir, 0, 3));
        return true;
    }

    void drawExtras(const DrawContext &ctx) const override {
        drawChrome(ctx, "Controls", "Pick a row, press A, then press the GamePad button to bind it.",
                   "Up/Down Move   A Rebind   L/R Player   B Back");
        drawShell(ctx);
    }

  private:
    void buildRows(App &app) {
        widgets_.resize(1);
        rows_.clear();
        const Palette &p = app.palette();
        const Color stripes[10] = {p.n64Blue, p.n64Green, p.n64Yellow, p.textMuted, p.n64Red,
                                   p.n64Red,  p.n64Yellow, p.n64Yellow, p.n64Yellow, p.n64Yellow};
        for (int c = 0; c < 10; ++c) {
            const int control = c;
            auto row = std::make_unique<ActionRow>(kN64Controls[c], stripes[c], [this, control]() {
                beginCapture(control);
            });
            row->setRightText(physicalFor(app.settings(), player_, control));
            row->bounds = {700.0f, 190.0f + 45.0f * static_cast<float>(c), 516.0f, 40.0f};
            rows_.push_back(row.get());
            add(std::move(row));
        }
        focusFirst();
        if (focus_ == 0 && widgets_.size() > 1) focus_ = 1;
    }

    void beginCapture(int control) {
        App &a = app();
        const int player = player_;
        a.showCapture(std::string("Bind ") + kN64Controls[control],
                      "Press a GamePad button for this control. B cancels.",
                      [this, control, player](uint32_t bit) {
                          const std::string name = kPhysicalNames[physicalIndexFromBit(bit)];
                          app().settings().setString(controlKey(player, control), name);
                          if (control < static_cast<int>(rows_.size())) rows_[control]->setRightText(name);
                          app().showToast(std::string(kN64Controls[control]) + " is now " + name);
                      });
    }

    // Draws the N64 controller outline and the bound physical button on each control.
    void drawShell(const DrawContext &ctx) const {
        const Palette &p = ctx.palette;
        const Rect shell{96.0f, 176.0f, 520.0f, 400.0f};
        fillChamferRect(ctx.gl, shell, 40.0f, withAlpha(p.accent, 0.22f * ctx.alpha));
        strokeRect(ctx.gl, shell, 2.0f, withAlpha(p.accent, 0.6f * ctx.alpha));
        // Three handle prongs under the shell.
        fillRect(ctx.gl, {250.0f, 560.0f, 40.0f, 60.0f}, withAlpha(p.accent, 0.22f * ctx.alpha));
        fillRect(ctx.gl, {330.0f, 560.0f, 40.0f, 60.0f}, withAlpha(p.accent, 0.22f * ctx.alpha));
        fillRect(ctx.gl, {410.0f, 560.0f, 40.0f, 60.0f}, withAlpha(p.accent, 0.22f * ctx.alpha));
        // Analog stick and D-pad (decorative).
        fillCircle(ctx.gl, 190.0f, 430.0f, 34.0f, withAlpha(p.surface, ctx.alpha), 24);
        fillCircle(ctx.gl, 190.0f, 430.0f, 22.0f, withAlpha(p.surfaceRaised, ctx.alpha), 20);
        fillRect(ctx.gl, {164.0f, 292.0f, 52.0f, 20.0f}, withAlpha(p.surface, ctx.alpha));
        fillRect(ctx.gl, {180.0f, 276.0f, 20.0f, 52.0f}, withAlpha(p.surface, ctx.alpha));

        // Where a label goes: centered on the button, or on a chip beside it (dx and dy shift a chip).
        enum class LabelSide { kInside, kLeft, kRight, kAbove, kBelow };
        struct Anchor {
            float x;
            float y;
            float r;
            Color color;
            int control;
            LabelSide side;
            float dy;
            float dx;
        };
        const Anchor anchors[] = {
            {150.0f, 200.0f, 24.0f, p.textMuted, 4, LabelSide::kInside, 0.0f, 0.0f},   // L
            {562.0f, 200.0f, 24.0f, p.textMuted, 5, LabelSide::kInside, 0.0f, 0.0f},   // R
            {356.0f, 214.0f, 18.0f, p.textMuted, 3, LabelSide::kRight, 0.0f, 0.0f},    // Z
            {356.0f, 300.0f, 16.0f, p.textMuted, 2, LabelSide::kLeft, 0.0f, 0.0f},     // Start
            {466.0f, 360.0f, 32.0f, p.n64Blue, 0, LabelSide::kInside, 0.0f, 0.0f},     // A
            {398.0f, 402.0f, 24.0f, p.n64Green, 1, LabelSide::kInside, 0.0f, 0.0f},    // B
            {540.0f, 290.0f, 16.0f, p.n64Yellow, 6, LabelSide::kAbove, 0.0f, 0.0f},    // C-Up
            {540.0f, 350.0f, 16.0f, p.n64Yellow, 7, LabelSide::kBelow, 0.0f, 24.0f},    // C-Down
            {508.0f, 320.0f, 16.0f, p.n64Yellow, 8, LabelSide::kLeft, -14.0f, 0.0f},   // C-Left
            {572.0f, 320.0f, 16.0f, p.n64Yellow, 9, LabelSide::kRight, 0.0f, 0.0f},    // C-Right
        };
        const int focusedControl = (focus_ >= 1 && focus_ <= 10) ? focus_ - 1 : -1;
        for (const Anchor &a : anchors) {
            if (a.control == focusedControl) {
                fillCircle(ctx.gl, a.x, a.y, a.r + 6.0f, withAlpha(p.focus, ctx.alpha), 24);
            }
            fillCircle(ctx.gl, a.x, a.y, a.r, withAlpha(a.color, ctx.alpha), 24);
            const std::string full = physicalFor(app().settings(), player_, a.control);
            const std::string name = full == "SELECT" ? std::string("SEL") : full;
            const float textW = ctx.text.width(kFaceBody, name);
            const float lineH = ctx.text.lineHeight(kFaceBody);
            if (a.side == LabelSide::kInside) {
                // Pick the dark or the light text color, whichever reads better on this button.
                const Color dark{0.04f, 0.05f, 0.07f, 1.0f};
                const Color label = contrastRatio(dark, a.color) >= contrastRatio(p.text, a.color) ? dark : p.text;
                ctx.text.draw(kFaceBody, a.x, a.y - lineH * 0.5f, name, withAlpha(label, ctx.alpha),
                              TextAlign::kCenter);
                continue;
            }
            const float padX = 10.0f;
            const float padY = 4.0f;
            const float gap = 10.0f;
            const float w = textW + 2.0f * padX;
            const float h = lineH + 2.0f * padY;
            float cx = a.x + a.dx;
            float cy = a.y + a.dy;
            switch (a.side) {
                case LabelSide::kLeft: cx = a.x - a.r - gap - w * 0.5f; break;
                case LabelSide::kRight: cx = a.x + a.r + gap + w * 0.5f; break;
                case LabelSide::kAbove: cy = a.y - a.r - gap - h * 0.5f; break;
                case LabelSide::kBelow: cy = a.y + a.r + gap + h * 0.5f; break;
                case LabelSide::kInside: break;
            }
            fillChamferRect(ctx.gl, Rect{cx - w * 0.5f, cy - h * 0.5f, w, h}, 6.0f, withAlpha(p.surface, ctx.alpha));
            strokeRect(ctx.gl, Rect{cx - w * 0.5f, cy - h * 0.5f, w, h}, 1.0f, withAlpha(p.outline, ctx.alpha));
            ctx.text.draw(kFaceBody, cx, cy - lineH * 0.5f, name, withAlpha(p.text, ctx.alpha), TextAlign::kCenter);
        }
    }

    int player_;
    int pendingPlayer_ = 0;
    bool hasPendingPlayer_ = false;
    TabBar *tabs_ = nullptr;
    std::vector<ActionRow *> rows_;
};

}  // namespace

std::unique_ptr<Screen> makeSettingsScreen(int tab) { return std::make_unique<SettingsScreen>(tab); }
std::unique_ptr<Screen> makeControlsScreen(int player) { return std::make_unique<ControlsScreen>(player); }

}  // namespace rmg_ui
