// Input snapshot the integrator fills once per frame. The UI never reads hardware itself.
#ifndef RMG_UI_INPUT_HPP
#define RMG_UI_INPUT_HPP

#include <cstdint>

namespace rmg_ui {

// Button bits of InputState::buttons.
enum Button : uint32_t {
    kButtonA = 1u << 0,
    kButtonB = 1u << 1,
    kButtonX = 1u << 2,
    kButtonY = 1u << 3,
    kButtonL = 1u << 4,
    kButtonR = 1u << 5,
    kButtonStart = 1u << 6,
    kButtonSelect = 1u << 7,
    kButtonUp = 1u << 8,
    kButtonDown = 1u << 9,
    kButtonLeft = 1u << 10,
    kButtonRight = 1u << 11,
};

// Number of Button bits in use.
inline constexpr int kButtonCount = 12;

// Per-frame input. Touch coordinates are on the UI canvas (1280x720), not the framebuffer.
struct InputState {
    uint32_t buttons = 0;     // OR of Button bits currently held.
    float stickX = 0.0f;      // Left stick, -1 (left) to 1 (right).
    float stickY = 0.0f;      // Left stick, -1 (down) to 1 (up).
    bool touchDown = false;   // GamePad touch screen is pressed.
    float touchX = 0.0f;
    float touchY = 0.0f;
};

}  // namespace rmg_ui

#endif  // RMG_UI_INPUT_HPP
