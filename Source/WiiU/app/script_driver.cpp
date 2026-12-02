#include "app/script_driver.hpp"

#include <coreinit/debug.h>

#include <cstdio>
#include <vector>

namespace wiiu_app {

bool ScriptDriver::load(const std::string &path) {
    active_ = false;
    steps_.clear();
    next_ = 0;

    FILE *file = std::fopen(path.c_str(), "rb");
    if (file == nullptr)
        return false;
    std::vector<char> buffer(rmg_ui::kMaxScriptBytes + 1);
    const std::size_t read = std::fread(buffer.data(), 1, buffer.size(), file);
    std::fclose(file);
    // The file is read from the SD card: refuse anything over the limit instead of truncating it.
    if (read > rmg_ui::kMaxScriptBytes) {
        OSReport("[app] script rejected: larger than %zu bytes\n", rmg_ui::kMaxScriptBytes);
        return false;
    }

    rmg_ui::ScriptParseResult result = rmg_ui::parseInputScript(std::string_view(buffer.data(), read));
    if (!result.ok) {
        OSReport("[app] script rejected: %s\n", result.error.c_str());
        return false;
    }
    steps_ = std::move(result.steps);
    start_ = OSGetTime();
    active_ = true;
    OSReport("[app] script loaded: %zu steps\n", steps_.size());
    return true;
}

void ScriptDriver::apply(rmg_ui::InputState *state) {
    if (!active_)
        return;
    const float elapsed = static_cast<float>(OSTicksToMicroseconds(OSGetTime() - start_)) / 1.0e6f;
    while (next_ < steps_.size() && steps_[next_].atSeconds <= elapsed) {
        const rmg_ui::ScriptStep &step = steps_[next_++];
        switch (step.command) {
        case rmg_ui::ScriptCommand::kTap:
            state->buttons |= step.buttonMask;
            break;
        case rmg_ui::ScriptCommand::kTouch:
            state->touchDown = true;
            state->touchX = step.x;
            state->touchY = step.y;
            break;
        case rmg_ui::ScriptCommand::kLog:
            OSReport("[app] script: %s\n", step.text.c_str());
            break;
        case rmg_ui::ScriptCommand::kGoto:
            OSReport("[app] script: goto is only for the UI demo, ignored (%s)\n", step.text.c_str());
            break;
        }
    }
}

}  // namespace wiiu_app
