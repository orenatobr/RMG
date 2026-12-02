/* Public interface of the Wii U video and RSP plugins (static, table based).
 *
 * The Wii U has no dlopen, so every plugin is linked into the application. A plugin "handle" is a
 * pointer to a NULL terminated table of {name, address} entries; the core resolves plugin entry points
 * through osal_dynlib_getproc (see osal/dynamiclib_static.c). The integrator passes these tables to
 * CoreAttachPlugin, and calls the PluginStartup entry of each plugin itself (the core never does).
 */
#ifndef RMG_WIIU_VIDEO_PLUGINS_H
#define RMG_WIIU_VIDEO_PLUGINS_H

#include "api/m64p_types.h"
#include "gx2gl/present.h"

#ifdef __cplusplus
extern "C" {
#endif

/** One entry of a static plugin or core API table. The last entry has name == NULL. */
struct wiiu_plugin_entry {
    const char *name;
    m64p_function addr;
};

/* The core handle passed to plugins is wiiu_core_symbols (rmgcore/wiiu_registry.h), the single generated core
 * table. Do not add a second core table. */

/** RSP HLE plugin (mupen64plus-rsp-hle, big-endian build). */
extern const struct wiiu_plugin_entry wiiu_rsp_hle_table[];

/** Returns the address stored under name in a plugin table, or NULL. */
m64p_function wiiu_plugin_find(const struct wiiu_plugin_entry *table, const char *name);

/** Calls the PluginStartup entry of a plugin table with wiiu_core_symbols as its core handle. */
m64p_error wiiu_plugin_startup(const struct wiiu_plugin_entry *table,
                               void *context, void (*debug_callback)(void *, int, const char *));

/** GLideN64 video plugin (mupenplus flavor, Wii U build). */
extern const struct wiiu_plugin_entry wiiu_gliden64_table[];

/** Gives the VidExt override the GX2GL context owned by the application (call before VidExt_Init). */
void wiiu_vidext_set_context(GX2GL_Context context);

/** Sets a per-frame hook called from VidExt_GL_SwapBuffers after the video plugin drew the frame and before
 * GX2GL_Present (context current, emulation thread). NULL disables it. The hook may clobber GL state: the
 * VidExt layer does not assume GL state is unchanged after the hook returns. No allocation per call.
 */
void wiiu_vidext_set_swap_hook(void (*hook)(void *user), void *user);

/** Installs the gx2gl backed VidExt override with CoreOverrideVidExt. Call after CoreStartup. */
void wiiu_vidext_install(void);

#ifdef __cplusplus
}
#endif

#endif /* RMG_WIIU_VIDEO_PLUGINS_H */
