/* Static replacement for the core's dlsym based osal_dynlib_getproc.
 * Plugins are linked statically on Wii U (there is no dlopen), so a "library handle" is a pointer to a
 * NULL terminated table of {name, address} entries registered by the frontend. */
#include <string.h>

#include "api/m64p_types.h"
#include "osal/dynamiclib.h"

m64p_function osal_dynlib_getproc(m64p_dynlib_handle LibHandle, const char *pccProcedureName)
{
    const struct { const char *name; m64p_function addr; } *entry = LibHandle;

    if (entry == NULL || pccProcedureName == NULL)
        return NULL;
    for (; entry->name != NULL; ++entry) {
        if (strcmp(entry->name, pccProcedureName) == 0)
            return entry->addr;
    }
    return NULL;
}
