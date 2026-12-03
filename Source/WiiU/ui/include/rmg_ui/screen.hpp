// Base class for one UI screen: owns its widgets, focus and transitions.
#ifndef RMG_UI_SCREEN_HPP
#define RMG_UI_SCREEN_HPP

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "rmg_ui/widgets.hpp"

namespace rmg_ui {

class App;

// Screens the App can open. Arguments (ints) select a tab, a slot or a mode.
enum class ScreenId {
    kSplash,
    kMainMenu,
    kBrowser,
    kSettings,   // arg: tab (0 Video, 1 Audio, 2 Input, 3 Menu).
    kControls,   // arg: player (0 to 3).
    kCredits,
    kInGame,     // Overlay menu over a running game.
    kSaveState,  // Slot picker to save.
    kLoadState,  // Slot picker to load.
};

class Screen {
  public:
    explicit Screen(ScreenId id) : id_(id) {}
    virtual ~Screen() = default;
    Screen(const Screen &) = delete;
    Screen &operator=(const Screen &) = delete;

    ScreenId id() const { return id_; }
    // Attaches the screen to its App. Called by the App before build().
    void bind(App &app) { app_ = &app; }

    // Called once after the screen is pushed. Creates the widgets.
    virtual void build(App &app) = 0;
    // Called every frame. The base implementation animates focus and fades in the screen.
    void update(App &app, float dt);
    // Called every frame after update(), before drawing (safe place to rebuild widgets).
    virtual void onUpdate(App &app, float dt) {
        (void)app;
        (void)dt;
    }
    // Draws the background, the widgets and any extras.
    void draw(const DrawContext &ctx) const;

    // Routes a set of newly pressed buttons (Button bits). Returns true if consumed.
    virtual bool onButton(App &app, uint32_t pressed);
    // Routes a tap at canvas coordinates. Returns true if a widget took it.
    virtual bool onTouch(App &app, float x, float y);

    // Screens drawn over the game (in-game menu) leave the frame transparent.
    virtual bool transparentBackground() const { return false; }

  protected:
    App &app() const { return *app_; }

    Widget *add(std::unique_ptr<Widget> widget);
    void clearWidgets();
    void setFocus(int index);
    void moveFocus(int dir);
    void focusFirst();
    // Shared chrome: title, subtitle and footer hints.
    void drawChrome(const DrawContext &ctx, const std::string &title, const std::string &subtitle,
                    const std::string &hint) const;
    // Hook for custom drawing (for example the controller diagram). Default draws nothing.
    virtual void drawExtras(const DrawContext &ctx) const { (void)ctx; }
    // Hook for left and right when the focused widget does not consume them. Default ignores them.
    virtual bool onPage(App &app, int dir) {
        (void)app;
        (void)dir;
        return false;
    }
    // Hook for X, Y, Start and Select. Default ignores them.
    virtual bool onShortcut(App &app, uint32_t bit) {
        (void)app;
        (void)bit;
        return false;
    }
    // B. Default closes the screen.
    virtual bool onBack(App &app);

    ScreenId id_;
    App *app_ = nullptr;
    std::vector<std::unique_ptr<Widget>> widgets_;
    int focus_ = -1;
    float enterT_ = 0.0f;
};

// Factories, one per screen file.
std::unique_ptr<Screen> makeSplashScreen();
std::unique_ptr<Screen> makeMainMenuScreen();
std::unique_ptr<Screen> makeCreditsScreen();
std::unique_ptr<Screen> makeBrowserScreen();
std::unique_ptr<Screen> makeSettingsScreen(int tab);
std::unique_ptr<Screen> makeControlsScreen(int player);
std::unique_ptr<Screen> makeInGameScreen();
std::unique_ptr<Screen> makeSlotScreen(bool saving);

// Draws the animated faceted backdrop used behind menus.
void drawBackdrop(const DrawContext &ctx);
// Draws the N64-style faceted logo centered at (cx, cy) with radius r. spin is in radians.
void drawFacetLogo(const DrawContext &ctx, float cx, float cy, float r, float spin);

}  // namespace rmg_ui

#endif  // RMG_UI_SCREEN_HPP
