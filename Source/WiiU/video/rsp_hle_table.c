/* Static table for the mupen64plus-rsp-hle plugin. The plugin is merged with the prefix "rsphle", so the
 * real symbols are rsphle_PluginStartup and so on. The table stores their addresses; the core casts
 * them to the real signatures, which are the ones in the mupen64plus plugin API. */
#include <stddef.h>

#include "api/m64p_types.h"

#include "video_plugins.h"

extern void rsphle_PluginStartup(void);
extern void rsphle_PluginShutdown(void);
extern void rsphle_PluginGetVersion(void);
extern void rsphle_DoRspCycles(void);
extern void rsphle_InitiateRSP(void);
extern void rsphle_RomClosed(void);

const struct wiiu_plugin_entry wiiu_rsp_hle_table[] = {
    {"PluginStartup", (m64p_function)rsphle_PluginStartup},
    {"PluginShutdown", (m64p_function)rsphle_PluginShutdown},
    {"PluginGetVersion", (m64p_function)rsphle_PluginGetVersion},
    {"DoRspCycles", (m64p_function)rsphle_DoRspCycles},
    {"InitiateRSP", (m64p_function)rsphle_InitiateRSP},
    {"RomClosed", (m64p_function)rsphle_RomClosed},
    {NULL, NULL},
};
