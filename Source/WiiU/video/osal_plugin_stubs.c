/* The mupen64plus-rsp-hle and video plugins call osal_dynlib_open/close for an optional external RSP
 * fallback. Wii U has no dynamic loading, so opening a library always fails. */
#include <stddef.h>

#include "m64p_types.h"
#include "osal_dynamiclib.h"

m64p_error osal_dynlib_open(m64p_dynlib_handle *pLibHandle, const char *pccLibraryPath)
{
    (void)pccLibraryPath;
    if (pLibHandle != NULL)
        *pLibHandle = NULL;
    return M64ERR_UNSUPPORTED;
}

m64p_error osal_dynlib_close(m64p_dynlib_handle LibHandle)
{
    (void)LibHandle;
    return M64ERR_SUCCESS;
}
