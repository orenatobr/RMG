// Reads the GamePad and Wii U controllers into the UI's InputState, once per frame.
#ifndef RMG_WIIU_APP_UI_INPUT_HPP
#define RMG_WIIU_APP_UI_INPUT_HPP

#include "app/script_driver.hpp"
#include "rmg_ui/input.hpp"

namespace wiiu_app {

/**
 * Menu input. Merges the GamePad (buttons, left stick, touch screen) with up to four Wii U Pro Controllers
 * (KPAD channels). Touch coordinates come back on the 1280x720 UI canvas.
 */
class UiInput {
  public:
    UiInput();
    UiInput(const UiInput &) = delete;
    UiInput &operator=(const UiInput &) = delete;

    /** Polls every device and returns the merged state. Safe to call every frame. */
    rmg_ui::InputState poll();

    /** Optional scripted input added on top of the devices (used by tests). */
    ScriptDriver &script() { return script_; }

  private:
    ScriptDriver script_;
};

}  // namespace wiiu_app

#endif  // RMG_WIIU_APP_UI_INPUT_HPP
