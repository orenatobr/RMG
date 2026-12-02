#include "app/ui_input.hpp"

#include <padscore/kpad.h>
#include <padscore/wpad.h>
#include <vpad/input.h>

#include <algorithm>

namespace wiiu_app {

namespace {

using rmg_ui::InputState;

void mergeGamePad(InputState &state) {
    VPADStatus status;
    VPADReadError error = VPAD_READ_NO_SAMPLES;
    if (VPADRead(VPAD_CHAN_0, &status, 1, &error) < 1 || error != VPAD_READ_SUCCESS)
        return;

    const uint32_t held = status.hold;
    struct Map { uint32_t vpad; uint32_t ui; };
    static const Map kMap[] = {
        {VPAD_BUTTON_A, rmg_ui::kButtonA},         {VPAD_BUTTON_B, rmg_ui::kButtonB},
        {VPAD_BUTTON_X, rmg_ui::kButtonX},         {VPAD_BUTTON_Y, rmg_ui::kButtonY},
        {VPAD_BUTTON_L, rmg_ui::kButtonL},         {VPAD_BUTTON_R, rmg_ui::kButtonR},
        {VPAD_BUTTON_PLUS, rmg_ui::kButtonStart},  {VPAD_BUTTON_MINUS, rmg_ui::kButtonSelect},
        {VPAD_BUTTON_UP, rmg_ui::kButtonUp},       {VPAD_BUTTON_DOWN, rmg_ui::kButtonDown},
        {VPAD_BUTTON_LEFT, rmg_ui::kButtonLeft},   {VPAD_BUTTON_RIGHT, rmg_ui::kButtonRight},
    };
    for (const Map &entry : kMap) {
        if ((held & entry.vpad) != 0)
            state.buttons |= entry.ui;
    }
    if (std::abs(status.leftStick.x) > std::abs(state.stickX)) state.stickX = status.leftStick.x;
    if (std::abs(status.leftStick.y) > std::abs(state.stickY)) state.stickY = status.leftStick.y;

    VPADTouchData calibrated;
    VPADGetTPCalibratedPoint(VPAD_CHAN_0, &calibrated, &status.tpNormal);
    if (calibrated.touched != 0) {
        state.touchDown = true;
        state.touchX = static_cast<float>(calibrated.x);
        state.touchY = static_cast<float>(calibrated.y);
    }
}

void mergeProController(InputState &state, KPADChan channel) {
    KPADStatus status;
    KPADError error = KPAD_ERROR_NO_SAMPLES;
    if (KPADReadEx(channel, &status, 1, &error) < 1 || error != KPAD_ERROR_OK)
        return;
    if (status.extensionType != WPAD_EXT_PRO_CONTROLLER)
        return;

    const uint32_t held = status.pro.hold;
    struct Map { uint32_t pro; uint32_t ui; };
    static const Map kMap[] = {
        {WPAD_PRO_BUTTON_A, rmg_ui::kButtonA},         {WPAD_PRO_BUTTON_B, rmg_ui::kButtonB},
        {WPAD_PRO_BUTTON_X, rmg_ui::kButtonX},         {WPAD_PRO_BUTTON_Y, rmg_ui::kButtonY},
        {WPAD_PRO_TRIGGER_L, rmg_ui::kButtonL},        {WPAD_PRO_TRIGGER_R, rmg_ui::kButtonR},
        {WPAD_PRO_BUTTON_PLUS, rmg_ui::kButtonStart},  {WPAD_PRO_BUTTON_MINUS, rmg_ui::kButtonSelect},
        {WPAD_PRO_BUTTON_UP, rmg_ui::kButtonUp},       {WPAD_PRO_BUTTON_DOWN, rmg_ui::kButtonDown},
        {WPAD_PRO_BUTTON_LEFT, rmg_ui::kButtonLeft},   {WPAD_PRO_BUTTON_RIGHT, rmg_ui::kButtonRight},
    };
    for (const Map &entry : kMap) {
        if ((held & entry.pro) != 0)
            state.buttons |= entry.ui;
    }
    if (std::abs(status.pro.leftStick.x) > std::abs(state.stickX)) state.stickX = status.pro.leftStick.x;
    if (std::abs(status.pro.leftStick.y) > std::abs(state.stickY)) state.stickY = status.pro.leftStick.y;
}

}  // namespace

UiInput::UiInput() {
    VPADInit();
    KPADInit();
    WPADEnableURCC(1);
}

rmg_ui::InputState UiInput::poll() {
    InputState state;
    mergeGamePad(state);
    for (int channel = 0; channel < 4; ++channel)
        mergeProController(state, static_cast<KPADChan>(channel));
    script_.apply(&state);
    return state;
}

}  // namespace wiiu_app
