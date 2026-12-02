/* Static table for the GLideN64 (mupenplus flavor) video plugin, merged with the prefix "gliden64". */
#include <stddef.h>

#include "api/m64p_types.h"

#include "video_plugins.h"

#define GLIDEN64_ENTRY(name) extern void gliden64_##name(void);
GLIDEN64_ENTRY(PluginStartup)
GLIDEN64_ENTRY(PluginShutdown)
GLIDEN64_ENTRY(PluginGetVersion)
GLIDEN64_ENTRY(ChangeWindow)
GLIDEN64_ENTRY(InitiateGFX)
GLIDEN64_ENTRY(MoveScreen)
GLIDEN64_ENTRY(ProcessDList)
GLIDEN64_ENTRY(ProcessRDPList)
GLIDEN64_ENTRY(RomOpen)
GLIDEN64_ENTRY(RomClosed)
GLIDEN64_ENTRY(ShowCFB)
GLIDEN64_ENTRY(UpdateScreen)
GLIDEN64_ENTRY(ViStatusChanged)
GLIDEN64_ENTRY(ViWidthChanged)
GLIDEN64_ENTRY(ReadScreen2)
GLIDEN64_ENTRY(SetRenderingCallback)
GLIDEN64_ENTRY(ResizeVideoOutput)
GLIDEN64_ENTRY(FBRead)
GLIDEN64_ENTRY(FBWrite)
GLIDEN64_ENTRY(FBGetFrameBufferInfo)
#undef GLIDEN64_ENTRY

#define GLIDEN64_ROW(name) {#name, (m64p_function)gliden64_##name}
const struct wiiu_plugin_entry wiiu_gliden64_table[] = {
    GLIDEN64_ROW(PluginStartup),
    GLIDEN64_ROW(PluginShutdown),
    GLIDEN64_ROW(PluginGetVersion),
    GLIDEN64_ROW(ChangeWindow),
    GLIDEN64_ROW(InitiateGFX),
    GLIDEN64_ROW(MoveScreen),
    GLIDEN64_ROW(ProcessDList),
    GLIDEN64_ROW(ProcessRDPList),
    GLIDEN64_ROW(RomOpen),
    GLIDEN64_ROW(RomClosed),
    GLIDEN64_ROW(ShowCFB),
    GLIDEN64_ROW(UpdateScreen),
    GLIDEN64_ROW(ViStatusChanged),
    GLIDEN64_ROW(ViWidthChanged),
    GLIDEN64_ROW(ReadScreen2),
    GLIDEN64_ROW(SetRenderingCallback),
    GLIDEN64_ROW(ResizeVideoOutput),
    GLIDEN64_ROW(FBRead),
    GLIDEN64_ROW(FBWrite),
    GLIDEN64_ROW(FBGetFrameBufferInfo),
    {NULL, NULL},
};
