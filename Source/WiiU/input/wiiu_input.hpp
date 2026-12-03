/*
 * Controller input for the Wii U port.
 *
 * wiiu_rmg_input_table is a static mupen64plus input plugin (registered as "RMG-Input.so"). It reads the
 * GamePad through VPAD and Wii U or Wii controllers through KPAD (Pro Controller, Classic Controller,
 * Wii Remote with Nunchuk), maps them to the N64 pad, drives the motor for the core's rumble pak and can replay a button
 * script instead of the hardware, so tests can drive menus and games without a human.
 *
 * The UI uses the functions in namespace wiiu_input. Every call is safe from another thread than the
 * emulation thread: the plugin publishes its results under a mutex.
 */
#ifndef WIIU_INPUT_WIIU_INPUT_HPP
#define WIIU_INPUT_WIIU_INPUT_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "WiiU/rmgcore/wiiu_registry.h"

namespace wiiu_input
{

// Number of N64 controllers (players) the plugin serves.
constexpr int kPlayerCount = 4;

// Wii U buttons, normalized: every device maps its own buttons to these bits.
// BUTTON_C_* are not physical: they are set while the right stick is pushed in that direction.
enum Button : uint32_t
{
    BUTTON_A        = 1u << 0,
    BUTTON_B        = 1u << 1,
    BUTTON_X        = 1u << 2,
    BUTTON_Y        = 1u << 3,
    BUTTON_L        = 1u << 4,
    BUTTON_R        = 1u << 5,
    BUTTON_ZL       = 1u << 6,
    BUTTON_ZR       = 1u << 7,
    BUTTON_PLUS     = 1u << 8,
    BUTTON_MINUS    = 1u << 9,
    BUTTON_HOME     = 1u << 10,
    BUTTON_UP       = 1u << 11,
    BUTTON_DOWN     = 1u << 12,
    BUTTON_LEFT     = 1u << 13,
    BUTTON_RIGHT    = 1u << 14,
    BUTTON_STICK_L  = 1u << 15,
    BUTTON_STICK_R  = 1u << 16,
    BUTTON_C_UP     = 1u << 17,
    BUTTON_C_DOWN   = 1u << 18,
    BUTTON_C_LEFT   = 1u << 19,
    BUTTON_C_RIGHT  = 1u << 20,
    // not buttons of a device: scripts use them to push the left stick fully
    BUTTON_LSTICK_UP    = 1u << 21,
    BUTTON_LSTICK_DOWN  = 1u << 22,
    BUTTON_LSTICK_LEFT  = 1u << 23,
    BUTTON_LSTICK_RIGHT = 1u << 24,
};

// N64 buttons, in the order of PlayerMapping::buttons.
enum class N64Button : uint8_t
{
    A,
    B,
    Z,
    Start,
    L,
    R,
    DUp,
    DDown,
    DLeft,
    DRight,
    CUp,
    CDown,
    CLeft,
    CRight,
    Count
};

constexpr size_t kN64ButtonCount = static_cast<size_t>(N64Button::Count);

// Where a player reads its input from. Wpad0 to Wpad3 are the KPAD channels.
enum class Source : uint8_t
{
    None,
    GamePad,
    Wpad0,
    Wpad1,
    Wpad2,
    Wpad3,
};

struct PlayerMapping
{
    Source source = Source::None;
    // fraction of the stick range (0 to 1) that is treated as zero
    float deadzone = 0.2f;
    // per N64 button: OR of Button bits, the N64 button is pressed when any of them is held
    std::array<uint32_t, kN64ButtonCount> buttons{};
};

struct PadState
{
    Source source = Source::None; // the source actually read for this player
    bool connected = false;
    uint32_t buttons = 0;         // OR of Button bits of the last poll, before the mapping
    float stickX = 0.0f;         // left stick, -1 to 1
    float stickY = 0.0f;
    float cStickX = 0.0f;        // right stick, -1 to 1
    float cStickY = 0.0f;
};

// Returns the last polled state of player (0 to 3). Returns an empty state for an invalid player.
PadState GetPadState(int player);

// Returns the mapping currently used for player (0 to 3).
PlayerMapping GetMapping(int player);

// Returns the default mapping for player: player 1 reads the GamePad, the others read Wpad channels.
PlayerMapping DefaultMapping(int player);

// Replaces the mapping of player when player and mapping are valid. Invalid arguments are rejected
// (the old mapping is kept) and logged. Returns true on success.
bool SetMapping(int player, const PlayerMapping& mapping);

// Loads a button script for player 1 and enables it: it replaces the hardware input of player 1.
// Format, one entry per line, lines starting with '#' and empty lines are ignored:
//   <poll> <BUTTON>[+<BUTTON>...]    the buttons held from that poll on (BUTTON as in wiiu_input.cpp)
//                                    LSTICK_UP, LSTICK_DOWN, LSTICK_LEFT and LSTICK_RIGHT push the left stick
//   <poll> NONE                      releases every button
// poll is the index of the GetKeys() poll of player 1 (one per emulated frame), it must not decrease.
// The file must be at most 16 KiB, have at most 512 entries and at most 128 characters per line.
// On any error the file is rejected, the previous script (if any) is kept and false is returned.
bool LoadScript(const std::string& path);

// Stops the script, player 1 reads the hardware again.
void ClearScript();

// Returns true while a script is loaded and active.
bool IsScriptActive();

}  // namespace wiiu_input

// The plugin table, registered as "RMG-Input.so" by the frontend.
extern "C" const wiiu_symbol wiiu_rmg_input_table[];

#endif  // WIIU_INPUT_WIIU_INPUT_HPP
