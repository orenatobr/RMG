/*
 * Input plugin self test: loads a button script and reads GetKeys() of the static RMG-Input table directly,
 * without the core. Logs every poll where the N64 buttons change, so the scripted sequence can be checked
 * in the Cemu log.
 */
#include <coreinit/debug.h>
#include <whb/proc.h>
#include <whb/sdcard.h>

#include <cstring>
#include <string>

#include "m64p/api/m64p_plugin.h"
#include "m64p/api/m64p_types.h"

#include "WiiU/input/wiiu_input.hpp"
#include "WiiU/rmgcore/wiiu_registry.h"

#define SCRIPT_RELATIVE_PATH "wiiu/apps/RMG/Config/input_script.txt"
#define TEST_POLLS 120u

int main(void)
{
    WHBProcInit();
    if (!WHBMountSdCard())
    {
        OSReport("[input-test] FAIL: cannot mount SD card\n");
        return 1;
    }

    const std::string base = WHBGetSdCardMountPath();
    int exitCode = 1;

    auto getKeys = reinterpret_cast<void (*)(int, BUTTONS*)>(
        wiiu_library_symbol(wiiu_rmg_input_table, "GetKeys"));
    auto romOpen = reinterpret_cast<int (*)(void)>(wiiu_library_symbol(wiiu_rmg_input_table, "RomOpen"));
    auto startup = reinterpret_cast<m64p_error (*)(m64p_dynlib_handle, void*, void (*)(void*, int, const char*))>(
        wiiu_library_symbol(wiiu_rmg_input_table, "PluginStartup"));

    if (getKeys == nullptr || romOpen == nullptr || startup == nullptr)
    {
        OSReport("[input-test] FAIL: table lookup\n");
    }
    else if (startup(nullptr, nullptr, nullptr) != M64ERR_SUCCESS || romOpen() != 1)
    {
        OSReport("[input-test] FAIL: PluginStartup or RomOpen\n");
    }
    else if (!wiiu_input::LoadScript(base + "/" + SCRIPT_RELATIVE_PATH))
    {
        OSReport("[input-test] FAIL: script rejected\n");
    }
    else
    {
        unsigned int previous = 0;
        for (unsigned int poll = 1; poll <= TEST_POLLS; ++poll)
        {
            BUTTONS keys{};
            getKeys(0, &keys);
            if (keys.Value != previous)
            {
                OSReport("[input-test] poll %u n64=0x%04x A=%d START=%d C_RIGHT=%d\n", poll,
                         static_cast<unsigned int>(keys.Value), keys.A_BUTTON, keys.START_BUTTON, keys.R_CBUTTON);
                previous = keys.Value;
            }
        }
        OSReport("[input-test] done after %u polls, script active=%d\n", TEST_POLLS,
                 wiiu_input::IsScriptActive() ? 1 : 0);
        exitCode = 0;
    }

    wiiu_input::ClearScript();
    WHBUnmountSdCard();
    return exitCode;
}
