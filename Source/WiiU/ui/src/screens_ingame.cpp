// In-game menu (overlay over the running game) and the save/load slot pickers.
#include <string>

#include "rmg_ui/app.hpp"
#include "rmg_ui/shapes.hpp"

namespace rmg_ui {
namespace {

constexpr float kPanelX = 420.0f;
constexpr float kPanelY = 110.0f;
constexpr float kPanelW = 440.0f;
constexpr float kPanelH = 520.0f;

class InGameScreen final : public Screen {
  public:
    InGameScreen() : Screen(ScreenId::kInGame) {}

    bool transparentBackground() const override { return true; }

    void build(App &app) override {
        clearWidgets();
        const Palette &p = app.palette();
        struct Entry {
            const char *label;
            Color stripe;
        };
        const Entry entries[] = {
            {"Resume", p.n64Red},
            {"Reset Game", p.n64Blue},
            {"Save State", p.n64Green},
            {"Load State", p.n64Yellow},
            {"Game Settings", p.accent},
            {"Exit to Menu", p.danger},
        };
        int index = 0;
        for (const Entry &e : entries) {
            const int i = index++;
            auto row = std::make_unique<ActionRow>(e.label, e.stripe, [this, i]() { choose(i); });
            row->bounds = {kPanelX + 20.0f, 228.0f + 66.0f * static_cast<float>(i), kPanelW - 40.0f, 56.0f};
            add(std::move(row));
        }
    }

    bool onShortcut(App &app, uint32_t bit) override {
        (void)app;
        if (bit == kButtonStart) {
            resume();
            return true;
        }
        return false;
    }

    bool onBack(App &app) override {
        (void)app;
        resume();
        return true;
    }

    void drawExtras(const DrawContext &ctx) const override {
        const Palette &p = ctx.palette;
        const Rect panel{kPanelX, kPanelY, kPanelW, kPanelH};
        fillChamferRect(ctx.gl, panel, 18.0f, withAlpha(p.surface, 0.97f * ctx.alpha));
        const Color strip[4] = {p.n64Red, p.n64Blue, p.n64Green, p.n64Yellow};
        for (int i = 0; i < 4; ++i) {
            fillRect(ctx.gl, {kPanelX + 110.0f * static_cast<float>(i), kPanelY, 110.0f, 6.0f},
                     withAlpha(strip[i], ctx.alpha));
        }
        ctx.text.draw(kFaceTitle, kPanelX + kPanelW * 0.5f, kPanelY + 40.0f, "Paused", withAlpha(p.text, ctx.alpha),
                      TextAlign::kCenter);
        ctx.text.draw(kFaceBody, kPanelX + kPanelW * 0.5f, kPanelY + 88.0f, "Start or B resumes",
                      withAlpha(p.textMuted, ctx.alpha), TextAlign::kCenter);
    }

  private:
    void resume() {
        App &a = app();
        a.host().onResume();
        a.resumeGame();
    }

    void choose(int index) {
        App &a = app();
        switch (index) {
            case 0:
                resume();
                break;
            case 1:
                a.showConfirm("Reset game?", "Power-cycles the running game. Unsaved progress is lost.", "Reset",
                              [&a]() {
                                  a.host().onReset();
                                  a.resumeGame();
                              });
                break;
            case 2:
                a.open(ScreenId::kSaveState);
                break;
            case 3:
                a.open(ScreenId::kLoadState);
                break;
            case 4:
                a.open(ScreenId::kSettings, 100);
                break;
            default:
                a.showConfirm("Exit to menu?", "Stops the game and returns to the main menu.", "Exit", [&a]() {
                    a.host().onCloseGame();
                    a.returnToMainMenu();
                });
                break;
        }
    }
};

class SlotScreen final : public Screen {
  public:
    explicit SlotScreen(bool saving) : Screen(saving ? ScreenId::kSaveState : ScreenId::kLoadState), saving_(saving) {}

    bool transparentBackground() const override { return false; }

    void build(App &app) override {
        clearWidgets();
        const Palette &p = app.palette();
        const Color stripes[kSaveSlotCount] = {p.n64Red, p.n64Blue, p.n64Green, p.n64Yellow};
        for (int i = 0; i < kSaveSlotCount; ++i) {
            const int slot = i;
            const bool used = app.slotUsed(slot);
            auto row = std::make_unique<ActionRow>("Slot " + std::to_string(i + 1), stripes[i],
                                                   [this, slot]() { choose(slot); });
            row->setRightText(used ? "Saved" : "Empty");
            row->bounds = {300.0f, 200.0f + 96.0f * static_cast<float>(i), 640.0f, 80.0f};
            add(std::move(row));
            auto thumb = std::make_unique<ThumbnailWidget>("Slot " + std::to_string(i + 1), used);
            thumb->bounds = {972.0f, 200.0f + 96.0f * static_cast<float>(i), 160.0f, 80.0f};
            add(std::move(thumb));
        }
    }

    void drawExtras(const DrawContext &ctx) const override {
        drawChrome(ctx, saving_ ? "Save State" : "Load State", "Empty slots cannot be loaded.",
                   "Up/Down Move   A Choose   B Back");
    }

  private:
    void choose(int slot) {
        App &a = app();
        const std::string number = std::to_string(slot + 1);
        if (saving_) {
            a.host().onSaveState(slot);
            a.markSlot(slot, true);
            a.showToast("Saved to slot " + number);
            a.back();
            return;
        }
        if (!a.slotUsed(slot)) {
            a.playSound(UiSound::kError);
            a.showToast("Slot " + number + " is empty");
            return;
        }
        a.host().onLoadState(slot);
        a.showToast("Loaded slot " + number);
        a.resumeGame();
    }

    bool saving_;
};

}  // namespace

std::unique_ptr<Screen> makeInGameScreen() { return std::make_unique<InGameScreen>(); }
std::unique_ptr<Screen> makeSlotScreen(bool saving) { return std::make_unique<SlotScreen>(saving); }

}  // namespace rmg_ui
