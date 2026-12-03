// Implementation of the scripted input parser.
#include "rmg_ui/input_script.hpp"

#include <algorithm>
#include <cstdlib>
#include <sstream>

#include "rmg_ui/input.hpp"

namespace rmg_ui {
namespace {

struct ButtonName {
    const char *name;
    unsigned mask;
};

const ButtonName kButtonNames[] = {
    {"A", kButtonA},         {"B", kButtonB},         {"X", kButtonX},         {"Y", kButtonY},
    {"L", kButtonL},         {"R", kButtonR},         {"START", kButtonStart}, {"SELECT", kButtonSelect},
    {"UP", kButtonUp},       {"DOWN", kButtonDown},   {"LEFT", kButtonLeft},   {"RIGHT", kButtonRight},
};

bool parseFloat(const std::string &token, float *out) {
    if (token.empty()) return false;
    char *end = nullptr;
    const float value = std::strtof(token.c_str(), &end);
    if (end == token.c_str() || *end != '\0') return false;
    *out = value;
    return true;
}

ScriptParseResult fail(int lineNumber, const std::string &message) {
    ScriptParseResult result;
    result.error = "line " + std::to_string(lineNumber) + ": " + message;
    return result;
}

}  // namespace

ScriptParseResult parseInputScript(std::string_view text) {
    ScriptParseResult result;
    if (text.size() > kMaxScriptBytes) return fail(0, "script is larger than the limit");

    std::istringstream stream{std::string(text)};
    std::string line;
    int lineNumber = 0;
    while (std::getline(stream, line)) {
        ++lineNumber;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.size() > kMaxScriptLine) return fail(lineNumber, "line is too long");
        std::istringstream tokens(line);
        std::string timeToken;
        if (!(tokens >> timeToken) || timeToken[0] == '#') continue;

        ScriptStep step;
        if (!parseFloat(timeToken, &step.atSeconds) || step.atSeconds < 0.0f || step.atSeconds > 86400.0f) {
            return fail(lineNumber, "bad time '" + timeToken + "'");
        }
        std::string command;
        tokens >> command;
        if (command == "tap") {
            std::string button;
            tokens >> button;
            bool found = false;
            for (const ButtonName &entry : kButtonNames) {
                if (button == entry.name) {
                    step.buttonMask = entry.mask;
                    found = true;
                    break;
                }
            }
            if (!found) return fail(lineNumber, "unknown button '" + button + "'");
            step.command = ScriptCommand::kTap;
        } else if (command == "touch") {
            std::string xs;
            std::string ys;
            tokens >> xs >> ys;
            if (!parseFloat(xs, &step.x) || !parseFloat(ys, &step.y)) return fail(lineNumber, "bad touch point");
            if (step.x < 0.0f || step.x > 1280.0f || step.y < 0.0f || step.y > 720.0f) {
                return fail(lineNumber, "touch point is outside the 1280x720 canvas");
            }
            step.command = ScriptCommand::kTouch;
        } else if (command == "goto") {
            tokens >> step.text;
            if (step.text.empty() || step.text.size() > 32) return fail(lineNumber, "bad screen name");
            step.command = ScriptCommand::kGoto;
        } else if (command == "log") {
            std::getline(tokens, step.text);
            if (!step.text.empty() && step.text[0] == ' ') step.text.erase(0, 1);
            step.command = ScriptCommand::kLog;
        } else {
            return fail(lineNumber, "unknown command '" + command + "'");
        }
        if (result.steps.size() >= kMaxScriptSteps) return fail(lineNumber, "too many steps");
        result.steps.push_back(step);
    }
    std::stable_sort(result.steps.begin(), result.steps.end(),
                     [](const ScriptStep &a, const ScriptStep &b) { return a.atSeconds < b.atSeconds; });
    result.ok = true;
    return result;
}

}  // namespace rmg_ui
