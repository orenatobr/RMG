// The UI application: screen stack, input routing, dialogs, toasts and the frame loop.
#ifndef RMG_UI_APP_HPP
#define RMG_UI_APP_HPP

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <gl/gl.h>

#include "rmg_ui/gl_renderer.hpp"
#include "rmg_ui/input.hpp"
#include "rmg_ui/memory_settings_store.hpp"
#include "rmg_ui/rom_source.hpp"
#include "rmg_ui/screen.hpp"
#include "rmg_ui/settings_store.hpp"
#include "rmg_ui/text.hpp"
#include "rmg_ui/theme.hpp"
#include "rmg_ui/ui_host.hpp"

namespace rmg_ui {

// Number of save-state slots shown in the slot pickers.
inline constexpr int kSaveSlotCount = 4;

class App {
  public:
    App(UiHost &host, SettingsStore &settings, RomSource &roms);
    ~App();
    App(const App &) = delete;
    App &operator=(const App &) = delete;

    // Creates the GL objects and the font atlas. A GL context must be current.
    bool init(int pixelWidth, int pixelHeight);
    void shutdown();

    // Framebuffer size in pixels. The integrator calls this when the output size changes.
    void setFramebufferSize(int pixelWidth, int pixelHeight);
    // Overlay mode means a game is running: the UI is drawn over the game frame already in the
    // framebuffer. With no menu open, frame() only draws toasts and leaves the game frame untouched.
    // Turning it off releases the menu backdrop.
    void setOverlay(bool overlay);
    bool overlay() const { return overlay_; }

    // Offscreen target for the next frames (0 = default framebuffer). Used by the demo to read frames back.
    void setRenderTarget(GLuint framebuffer);
    // Logs every draw's vertex layout through OSReport (debugging only).
    void setRendererTrace(bool enabled);
    void setRendererPerSubmitAttribs(bool enabled);

    // Advances the UI by dt seconds with the given input and draws one frame.
    // Sets the full GL state it needs first, so the emulator's state changes do not matter.
    void frame(const InputState &input, float dt);

    // Navigation. These take effect at the start of the next frame.
    void open(ScreenId id, int arg = 0);
    void replaceWith(ScreenId id, int arg = 0);
    // Clears the stack and shows id as the only screen.
    void setRoot(ScreenId id, int arg = 0);
    void back();
    // Shows the in-game menu over the running game and resumes emulation when closed.
    void openInGameMenu();
    // Closes all menus and returns to the in-game HUD (no menu), used after resume.
    void resumeGame();
    // Stops the game and returns to the main menu.
    void returnToMainMenu();

    // Dialogs and notifications.
    void showConfirm(const std::string &title, const std::string &message, const std::string &confirmLabel,
                     std::function<void()> onConfirm);
    void showCapture(const std::string &title, const std::string &message,
                     std::function<void(uint32_t bit)> onCapture);
    void showToast(const std::string &text);
    void playSound(UiSound sound);

    // Services for screens.
    UiHost &host() { return host_; }
    SettingsStore &settings() { return settings_; }
    RomSource &roms() { return roms_; }
    const TextRenderer &text() const { return text_; }
    const Palette &palette() const { return palette_; }
    bool reducedMotion() const { return reducedMotion_; }
    MotionTokens motion() const;
    float motionDuration(float seconds) const { return reducedMotion_ ? 0.0f : seconds; }
    AccentTheme accent() const { return accent_; }
    void setAccent(AccentTheme accent);
    void setReducedMotion(bool on) { reducedMotion_ = on; }
    void setRomRoot(const std::string &root);
    const std::string &romRoot() const { return romRoot_; }
    const std::string &romDir() const { return romDir_; }
    void setRomDir(const std::string &dir) { romDir_ = dir; }
    bool slotUsed(int slot) const;
    void markSlot(int slot, bool used);
    // Set by the in-game menu so the stack and overlay are reset on return.
    bool inGame() const { return inGame_; }
    void setInGame(bool inGame) { inGame_ = inGame; }

    // Called by the integrator after a settings change made outside the UI, to reapply theme and motion.
    void reloadSettings();

  private:
    struct DialogView;
    struct Toast {
        std::string text;
        float age = 0.0f;
        float life = 2.5f;
    };

    void applyDeferred();
    void routeTouch(float x, float y);
    void updateDialog(float dt);
    void draw(float dt);
    void drawDialog(const DrawContext &ctx) const;
    void drawToasts(const DrawContext &ctx) const;
    void finishDialog();
    void updateRepeat(uint32_t held, uint32_t pressed, float dt, uint32_t *emit);

    UiHost &host_;
    SettingsStore &settings_;
    RomSource &roms_;
    GlRenderer gl_;
    TextRenderer text_{gl_};
    Palette palette_{};
    AccentTheme accent_ = AccentTheme::kGrape;
    bool reducedMotion_ = false;
    bool overlay_ = false;
    bool inGame_ = false;
    bool ready_ = false;
    int pixelWidth_ = 0;
    int pixelHeight_ = 0;
    float time_ = 0.0f;
    std::string romRoot_;
    std::string romDir_;
    std::array<bool, kSaveSlotCount> slots_{};
    uint32_t prevButtons_ = 0;
    bool prevTouch_ = false;
    std::array<float, kButtonCount> repeatTimer_{};
    std::vector<std::unique_ptr<Screen>> stack_;
    std::vector<std::function<void()>> deferred_;
    std::unique_ptr<DialogView> dialog_;
    std::vector<Toast> toasts_;
};

}  // namespace rmg_ui

#endif  // RMG_UI_APP_HPP
