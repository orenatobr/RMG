// Callbacks from the UI into the emulator integrator.
#ifndef RMG_UI_UI_HOST_HPP
#define RMG_UI_UI_HOST_HPP

#include <string>

namespace rmg_ui {

// Short UI sound cues. The UI only names them; the host decides what (if anything) to play.
enum class UiSound {
    kMove,
    kSelect,
    kBack,
    kError,
    kToast,
};

class UiHost {
  public:
    virtual ~UiHost() = default;

    // Starts emulation of the ROM at path (a file on the SD card).
    virtual void onLaunchRom(const std::string &path) = 0;
    // Closes the in-game menu and continues emulation.
    virtual void onResume() = 0;
    // Resets the running game (power cycle).
    virtual void onReset() = 0;
    // Saves or loads the state in slot (0 to 3).
    virtual void onSaveState(int slot) = 0;
    virtual void onLoadState(int slot) = 0;
    // Stops the running game and returns to the main menu.
    virtual void onCloseGame() = 0;
    // Quits the application.
    virtual void onExit() = 0;
    // Optional sound hook. The default does nothing.
    virtual void onUiSound(UiSound sound) { (void)sound; }

    /**
     * GL texture holding the last emulated frame, drawn as the in-game menu backdrop. Return 0 when none is
     * available; the menu then draws over a solid dim background. The texture must stay valid while menus are open.
     */
    virtual unsigned int gameFrameTexture() const { return 0; }
};

}  // namespace rmg_ui

#endif  // RMG_UI_UI_HOST_HPP
