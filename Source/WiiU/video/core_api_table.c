/* Plugin helpers. The core handle given to plugins is the generated core symbol table
 * (wiiu_core_symbols, from cmake/RmgCore.cmake, built from the core's api_export.ver). There is no second,
 * hand written core table: the final app must have exactly one. */
#include <stddef.h>
#include <string.h>

#include "api/m64p_common.h"
#include "api/m64p_types.h"

#include "../rmgcore/wiiu_registry.h"
#include "video_plugins.h"

m64p_function wiiu_plugin_find(const struct wiiu_plugin_entry *table, const char *name)
{
    const struct wiiu_plugin_entry *e;

    for (e = table; e != NULL && e->name != NULL; ++e) {
        if (strcmp(e->name, name) == 0)
            return e->addr;
    }
    return NULL;
}

m64p_error wiiu_plugin_startup(const struct wiiu_plugin_entry *table,
                               void *context, void (*debug_callback)(void *, int, const char *))
{
    m64p_function fn = wiiu_plugin_find(table, "PluginStartup");
    if (fn == NULL)
        return M64ERR_INPUT_INVALID;
    return ((ptr_PluginStartup)fn)((m64p_dynlib_handle)wiiu_core_symbols, context, debug_callback);
}
