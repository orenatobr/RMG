// Optional scripted input for the application, so menus and games can be driven without a human in tests.
#ifndef RMG_WIIU_APP_SCRIPT_DRIVER_HPP
#define RMG_WIIU_APP_SCRIPT_DRIVER_HPP

#include <cstddef>
#include <string>
#include <vector>

#include <coreinit/time.h>

#include "rmg_ui/input.hpp"
#include "rmg_ui/input_script.hpp"

namespace wiiu_app {

/**
 * Replays an rmg_ui input script ("<seconds> tap|touch|log ...") against the real-time clock. "goto" steps
 * belong to the UI demo and are logged and ignored here.
 */
class ScriptDriver {
  public:
    /**
     * Loads the script at path. Returns false (and stays inactive) when the file is missing, larger than
     * rmg_ui::kMaxScriptBytes or invalid.
     */
    bool load(const std::string &path);

    bool active() const { return active_; }

    /** Adds the steps due since the last call to state. Call at most once per frame. */
    void apply(rmg_ui::InputState *state);

  private:
    std::vector<rmg_ui::ScriptStep> steps_;
    std::size_t next_ = 0;
    OSTime start_ = 0;
    bool active_ = false;
};

}  // namespace wiiu_app

#endif  // RMG_WIIU_APP_SCRIPT_DRIVER_HPP
