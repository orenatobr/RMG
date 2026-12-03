// Connects the UI to RMG-Core: launches games and runs the in-game menu over the running emulation.
#ifndef RMG_WIIU_APP_EMULATOR_HOST_HPP
#define RMG_WIIU_APP_EMULATOR_HOST_HPP

#include <string>

#include "app/core_settings_store.hpp"
#include "app/ui_input.hpp"
#include "rmg_ui/app.hpp"
#include "rmg_ui/ui_host.hpp"

namespace wiiu_app {

/**
 * UiHost implementation. The emulator runs blocking on the calling thread (CoreStartEmulation), so the
 * in-game menu is run from the video swap hook as a nested loop while emulation is paused.
 */
class EmulatorHost final : public rmg_ui::UiHost {
  public:
    EmulatorHost(CoreSettingsStore &settings, UiInput &input) : settings_(settings), input_(input) {}

    /** Gives the host the UI so it can open the overlay. Call once before running. */
    void attach(rmg_ui::App *app) { app_ = app; }

    // rmg_ui::UiHost
    void onLaunchRom(const std::string &path) override;
    void onResume() override { menuResult_ = MenuResult::kResume; }
    void onReset() override;
    void onSaveState(int slot) override;
    void onLoadState(int slot) override;
    void onCloseGame() override { menuResult_ = MenuResult::kCloseGame; }
    void onExit() override;
    unsigned int gameFrameTexture() const override { return gameFrame_; }

    /** Takes the ROM requested by the UI, if any. Returns false when nothing is pending. */
    bool takePendingRom(std::string *path);

    /** Runs the game at path until it stops. Returns true when the core reported success. */
    bool runGame(const std::string &path);

    bool exitRequested() const { return exitRequested_; }

    /** Video swap hook: runs once per emulated frame on the emulation thread. */
    static void swapHook(void *self);

  private:
    enum class MenuResult { kNone, kResume, kCloseGame, kExit };

    void onFrame();
    void runInGameMenu();
    void captureGameFrame();
    void refreshSaveSlots();
    void finishMenuResult(MenuResult result);

    CoreSettingsStore &settings_;
    UiInput &input_;
    rmg_ui::App *app_ = nullptr;
    std::string pendingRom_;
    MenuResult menuResult_ = MenuResult::kNone;
    bool exitRequested_ = false;
    bool gameRunning_ = false;
    unsigned frames_ = 0;
    unsigned previousButtons_ = 0;
    unsigned int gameFrame_ = 0;  // GL texture with the frame shown behind the in-game menu
};

}  // namespace wiiu_app

#endif  // RMG_WIIU_APP_EMULATOR_HOST_HPP
