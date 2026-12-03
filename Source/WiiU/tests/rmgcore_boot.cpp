/*
 * Milestone A harness: boots a ROM through RMG-Core's real API (CoreInit, CoreApplyPluginSettings,
 * CoreOpenRom, CoreAttachPlugins, CoreStartEmulation) with every library resolved from the static registry
 * (Source/WiiU/rmgcore/wiiu_registry.h). The video plugin counts VI updates and stops the emulation after a
 * fixed number of frames, then the harness shuts RMG-Core down cleanly.
 *
 * The RSP and audio entries are no-op stubs here, the real audio plugin replaces them in a later milestone.
 */
#include <coreinit/debug.h>
#include <coreinit/time.h>
#include <whb/proc.h>
#include <whb/sdcard.h>

#include <cstdio>
#include <string>

#include "m64p/api/m64p_plugin.h"
#include "m64p/api/m64p_types.h"

#include "Callback.hpp"
#include "Core.hpp"
#include "Emulation.hpp"
#include "Error.hpp"
#include "Plugins.hpp"
#include "Settings.hpp"

#include "WiiU/audio/wiiu_audio.hpp"
#include "WiiU/input/wiiu_input.hpp"
#include "WiiU/rmgcore/wiiu_registry.h"

// relative to the SD card root, a unique name so the shared rom.z64 of other tests is never touched
#define ROM_RELATIVE_PATH "rmg/roms/core_bk.z64"
#define STOP_AFTER_VIS 600u
#define INPUT_SCRIPT_RELATIVE_PATH "wiiu/apps/RMG/Config/input_script.txt"

static OSTime l_start;
static unsigned int l_viCount;

//
// Logging
//

static void log_error(const char* what)
{
    OSReport("[rmgcore] %s: %s\n", what, CoreGetError().c_str());
}

static void debug_callback(enum CoreDebugMessageType type, std::string context, std::string message)
{
    OSReport("[core:%d] %s%s\n", static_cast<int>(type), context.c_str(), message.c_str());
}

static void state_callback(enum CoreStateCallbackType type, int value)
{
    OSReport("[state] type=%d value=%d\n", static_cast<int>(type), value);
}

//
// Counting video plugin: one UpdateScreen per VI, stops the emulation after STOP_AFTER_VIS frames.
//

static m64p_error gfx_PluginStartup(m64p_dynlib_handle core, void* context, void (*debugCallback)(void*, int, const char*))
{
    (void)core; (void)context; (void)debugCallback;
    return M64ERR_SUCCESS;
}
static m64p_error gfx_PluginShutdown(void) { return M64ERR_SUCCESS; }
static m64p_error gfx_PluginGetVersion(m64p_plugin_type* type, int* version, int* apiVersion, const char** name, int* caps)
{
    if (type) *type = M64PLUGIN_GFX;
    if (version) *version = 0x010000;
    if (apiVersion) *apiVersion = 0x020200;
    if (name) *name = "rmg-wiiu vi counter";
    if (caps) *caps = 0;
    return M64ERR_SUCCESS;
}
static void gfx_ChangeWindow(void) {}
static int gfx_InitiateGFX(GFX_INFO info) { (void)info; return 1; }
static void gfx_MoveScreen(int x, int y) { (void)x; (void)y; }
static void gfx_ProcessDList(void) {}
static void gfx_ProcessRDPList(void) {}
static int gfx_RomOpen(void) { return 1; }
static void gfx_RomClosed(void) {}
static void gfx_ShowCFB(void) {}
static void gfx_UpdateScreen(void)
{
    unsigned int n = ++l_viCount;
    if (n % 60 == 0)
    {
        double secs = static_cast<double>(OSTicksToMilliseconds(OSGetTime() - l_start)) / 1000.0;
        OSReport("[vi] %u (%.1f VI/s avg)\n", n, secs > 0 ? static_cast<double>(n) / secs : 0.0);
    }
    if (n >= STOP_AFTER_VIS)
    {
        CoreStopEmulation();
    }
}
static void gfx_ViStatusChanged(void) {}
static void gfx_ViWidthChanged(void) {}
static void gfx_ReadScreen2(void* dest, int* width, int* height, int front)
{
    (void)dest; (void)front;
    if (width) *width = 0;
    if (height) *height = 0;
}
static void gfx_SetRenderingCallback(void (*callback)(int)) { (void)callback; }
static void gfx_ResizeVideoOutput(int width, int height) { (void)width; (void)height; }
static void gfx_FBRead(unsigned int addr) { (void)addr; }
static void gfx_FBWrite(unsigned int addr, unsigned int size) { (void)addr; (void)size; }
static void gfx_FBGetFrameBufferInfo(void* p) { (void)p; }

//
// No-op RSP stub (replaced by the video team RSP HLE plugin).
//

static m64p_error stub_PluginStartup(m64p_dynlib_handle core, void* context, void (*debugCallback)(void*, int, const char*))
{
    (void)core; (void)context; (void)debugCallback;
    return M64ERR_SUCCESS;
}
static m64p_error stub_PluginShutdown(void) { return M64ERR_SUCCESS; }
static m64p_error stub_RspGetVersion(m64p_plugin_type* type, int* version, int* apiVersion, const char** name, int* caps)
{
    if (type) *type = M64PLUGIN_RSP;
    if (version) *version = 0x010000;
    if (apiVersion) *apiVersion = 0x020000;
    if (name) *name = "rmg-wiiu rsp stub";
    if (caps) *caps = 0;
    return M64ERR_SUCCESS;
}
static unsigned int stub_DoRspCycles(unsigned int cycles) { return cycles; }
static void stub_InitiateRSP(RSP_INFO info, unsigned int* cycleCount) { (void)info; if (cycleCount) *cycleCount = 0; }
static int stub_RomOpen(void) { return 1; }
static void stub_RomClosed(void) {}
static void stub_SDL_KeyDown(int keymod, int keysym) { (void)keymod; (void)keysym; }

#define ENTRY(prefix, name) {#name, reinterpret_cast<wiiu_function>(prefix##_##name)}

static const wiiu_symbol l_gfxTable[] = {
    ENTRY(gfx, PluginStartup), ENTRY(gfx, PluginShutdown), ENTRY(gfx, PluginGetVersion),
    ENTRY(gfx, ChangeWindow), ENTRY(gfx, InitiateGFX), ENTRY(gfx, MoveScreen), ENTRY(gfx, ProcessDList),
    ENTRY(gfx, ProcessRDPList), ENTRY(gfx, RomOpen), ENTRY(gfx, RomClosed), ENTRY(gfx, ShowCFB),
    ENTRY(gfx, UpdateScreen), ENTRY(gfx, ViStatusChanged), ENTRY(gfx, ViWidthChanged), ENTRY(gfx, ReadScreen2),
    ENTRY(gfx, SetRenderingCallback), ENTRY(gfx, ResizeVideoOutput), ENTRY(gfx, FBRead), ENTRY(gfx, FBWrite),
    ENTRY(gfx, FBGetFrameBufferInfo),
    {nullptr, nullptr},
};

static const wiiu_symbol l_rspTable[] = {
    {"PluginStartup", reinterpret_cast<wiiu_function>(stub_PluginStartup)},
    {"PluginShutdown", reinterpret_cast<wiiu_function>(stub_PluginShutdown)},
    {"PluginGetVersion", reinterpret_cast<wiiu_function>(stub_RspGetVersion)},
    {"DoRspCycles", reinterpret_cast<wiiu_function>(stub_DoRspCycles)},
    {"InitiateRSP", reinterpret_cast<wiiu_function>(stub_InitiateRSP)},
    {"RomClosed", reinterpret_cast<wiiu_function>(stub_RomClosed)},
    {nullptr, nullptr},
};

static bool register_libraries(void)
{
    return wiiu_register_library("mupen64plus.so", wiiu_core_symbols) &&
           wiiu_register_library("mupen64plus-video-GLideN64.so", l_gfxTable) &&
           wiiu_register_library("mupen64plus-rsp-hle.so", l_rspTable) &&
           wiiu_register_library("RMG-Audio.so", wiiu_rmg_audio_table) &&
           wiiu_register_library("RMG-Input.so", wiiu_rmg_input_table);
}

int main(void)
{
    WHBProcInit();
    if (!WHBMountSdCard())
    {
        OSReport("[rmgcore] FAIL: cannot mount SD card\n");
        return 1;
    }

    const std::string romPath = std::string(WHBGetSdCardMountPath()) + "/" + ROM_RELATIVE_PATH;
    OSReport("[rmgcore] rom=%s\n", romPath.c_str());

    int exitCode = 1;
    if (!register_libraries())
    {
        OSReport("[rmgcore] FAIL: registry rejected a library\n");
    }
    else
    {
        CoreSetupCallbacks(debug_callback, state_callback);
        CoreSetPrintDebugCallback(false);
        do
        {
            if (!CoreInit())
            {
                log_error("CoreInit");
                break;
            }
            OSReport("[rmgcore] CoreInit ok\n");

            // the RMG default CPU emulator needs the dynamic recompiler, which does not exist on PowerPC
            CoreSettingsSetValue(SettingsID::Core_CPU_Emulator, 1);

            if (!CoreApplyPluginSettings())
            {
                log_error("CoreApplyPluginSettings");
                break;
            }
            // optional button script for player 1, the file lives in the RMG config directory
            const std::string scriptPath = std::string(WHBGetSdCardMountPath()) + "/" + INPUT_SCRIPT_RELATIVE_PATH;
            if (std::FILE* probe = std::fopen(scriptPath.c_str(), "rb"))
            {
                std::fclose(probe);
                wiiu_input::LoadScript(scriptPath);
            }

            // CoreStartEmulation() opens the ROM, applies the ROM plugin settings and attaches the plugins
            if (!CoreArePluginsReady())
            {
                log_error("CoreArePluginsReady");
                break;
            }
            OSReport("[rmgcore] plugins ready, starting ROM %s\n", romPath.c_str());

            l_start = OSGetTime();
            if (!CoreStartEmulation(romPath, ""))
            {
                log_error("CoreStartEmulation");
                break;
            }
            OSReport("[rmgcore] emulation finished after %u VI\n", l_viCount);
            exitCode = 0;
        } while (false);

        CoreShutdown();
        OSReport("[rmgcore] shutdown done, exit=%d\n", exitCode);
    }

    WHBUnmountSdCard();
    return exitCode;
}
