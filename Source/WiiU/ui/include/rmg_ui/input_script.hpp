// Scripted input timeline used to drive the demo app (and to screenshot every screen without a human).
#ifndef RMG_UI_INPUT_SCRIPT_HPP
#define RMG_UI_INPUT_SCRIPT_HPP

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace rmg_ui {

enum class ScriptCommand {
    kTap,    // Press and release a button for one frame.
    kTouch,  // Touch the GamePad screen at canvas coordinates (x, y) for one frame.
    kGoto,   // Jump to a named demo screen.
    kLog,    // Write text to the debug log.
};

struct ScriptStep {
    float atSeconds = 0.0f;
    ScriptCommand command = ScriptCommand::kTap;
    unsigned buttonMask = 0;  // kTap: one Button bit.
    float x = 0.0f;           // kTouch.
    float y = 0.0f;           // kTouch.
    std::string text;         // kGoto screen name or kLog text.
};

struct ScriptParseResult {
    bool ok = false;
    std::vector<ScriptStep> steps;  // Sorted by atSeconds, stable for equal times.
    std::string error;              // Set when ok is false, with the 1-based line number.
};

// Script limits. Inputs are read from the SD card, so every one is enforced.
inline constexpr std::size_t kMaxScriptBytes = 8192;
inline constexpr std::size_t kMaxScriptLine = 128;
inline constexpr std::size_t kMaxScriptSteps = 256;

// Parses lines of the form "<seconds> <command> [arguments]". Lines starting with '#' are comments.
// Commands: "tap BUTTON", "touch X Y", "goto SCREEN", "log TEXT".
// Buttons: A B X Y L R START SELECT UP DOWN LEFT RIGHT.
ScriptParseResult parseInputScript(std::string_view text);

}  // namespace rmg_ui

#endif  // RMG_UI_INPUT_SCRIPT_HPP
