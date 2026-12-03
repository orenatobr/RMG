/* VidExt override backed by gx2gl (OpenGL 3.3 core over GX2).
 *
 * The application owns one GX2GL context. wiiu_vidext_set_context() hands it to this module (the UI shares
 * it). If no context was set, VidExt_Init creates one. SetVideoMode never creates a context, it only makes
 * the owned one current. SwapBuffers is GX2GL_Present.
 *
 * GL state: the video plugin (GLideN64) changes GL state freely. The UI must set the state it needs at the
 * start of every frame, because nothing restores it between a plugin frame and the UI frame.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#if defined(RMG_WIIU_PROBES)
#include <gl/gl.h>
#endif

#include "m64p_frontend.h"
#include "m64p_types.h"
#include "m64p_vidext.h"

#include "gx2gl/present.h"
#include "gx2gl/proc.h"

#include "video_log.h"
#include "video_plugins.h"

#define ATTR_COUNT (M64P_GL_CONTEXT_PROFILE_MASK + 1)

static GX2GL_Context g_context = NULL;
static int g_context_owned_by_app = 0;
static int g_width = 1280;
static int g_height = 720;
static int g_attr[ATTR_COUNT];
static int g_attr_set[ATTR_COUNT];

void wiiu_vidext_set_context(GX2GL_Context context)
{
    g_context = context;
    g_context_owned_by_app = context != NULL;
}

static m64p_error vx_Init(void)
{
    if (g_context == NULL) {
        g_context = GX2GL_CreateContext();
        if (g_context == NULL) {
            WIIU_VIDEO_LOG("VidExt_Init: GX2GL_CreateContext failed");
            return M64ERR_SYSTEM_FAIL;
        }
        g_context_owned_by_app = 0;
    }
    /* gx2gl returns 0 on success (MakeCurrent also opens the frame, BeginFrame is a no-op when open). */
    if (GX2GL_MakeCurrent(g_context) != 0) {
        WIIU_VIDEO_LOG("VidExt_Init: GX2GL_MakeCurrent failed");
        return M64ERR_SYSTEM_FAIL;
    }
    return M64ERR_SUCCESS;
}

static m64p_error vx_InitWithRenderMode(m64p_render_mode mode)
{
    if (mode != M64P_RENDER_OPENGL)
        return M64ERR_UNSUPPORTED;
    return vx_Init();
}

static m64p_error vx_Quit(void)
{
    /* The context is kept: it is owned by the application or reused by the next Init. */
    return M64ERR_SUCCESS;
}

static m64p_error vx_ListModes(m64p_2d_size *sizes, int *num)
{
    if (num == NULL)
        return M64ERR_INPUT_ASSERT;
    if (sizes != NULL && *num >= 1) {
        sizes[0].uiWidth = 1280;
        sizes[0].uiHeight = 720;
    }
    *num = 1;
    return M64ERR_SUCCESS;
}

static m64p_error vx_ListRates(m64p_2d_size size, int *num, int *rates)
{
    (void)size;
    if (num == NULL)
        return M64ERR_INPUT_ASSERT;
    if (rates != NULL && *num >= 1)
        rates[0] = 60;
    *num = 1;
    return M64ERR_SUCCESS;
}

static m64p_error vx_SetMode(int width, int height, int bpp, int mode, int flags)
{
    (void)bpp; (void)mode; (void)flags;
    if (width <= 0 || height <= 0)
        return M64ERR_INPUT_INVALID;
    g_width = width;
    g_height = height;
    /* Reuse the owned context. Only make it current if nothing is current yet. */
    if (g_context == NULL)
        return vx_Init();
    return M64ERR_SUCCESS;
}

static m64p_error vx_SetModeWithRate(int width, int height, int rate, int bpp, int mode, int flags)
{
    (void)rate;
    return vx_SetMode(width, height, bpp, mode, flags);
}

static m64p_function vx_GLGetProc(const char *name)
{
    void *addr = GX2GL_GetProcAddress(name);
    if (addr == NULL && name != NULL)
        WIIU_VIDEO_LOG("GL_GetProcAddress miss: %s", name);
    return (m64p_function)addr;
}

static m64p_error vx_GLSetAttr(m64p_GLattr attr, int value)
{
    if (attr < 0 || attr >= ATTR_COUNT)
        return M64ERR_INPUT_INVALID;
    /* Accepted and stored. gx2gl has one fixed configuration, so the values do not change the context. */
    g_attr[attr] = value;
    g_attr_set[attr] = 1;
    return M64ERR_SUCCESS;
}

static m64p_error vx_GLGetAttr(m64p_GLattr attr, int *value)
{
    if (value == NULL || attr < 0 || attr >= ATTR_COUNT)
        return M64ERR_INPUT_ASSERT;
    if (g_attr_set[attr]) {
        *value = g_attr[attr];
        return M64ERR_SUCCESS;
    }
    switch (attr) {
    case M64P_GL_DOUBLEBUFFER:        *value = 1; break;
    case M64P_GL_BUFFER_SIZE:         *value = 32; break;
    case M64P_GL_DEPTH_SIZE:          *value = 24; break;
    case M64P_GL_RED_SIZE:
    case M64P_GL_GREEN_SIZE:
    case M64P_GL_BLUE_SIZE:
    case M64P_GL_ALPHA_SIZE:          *value = 8; break;
    case M64P_GL_CONTEXT_MAJOR_VERSION: *value = 3; break;
    case M64P_GL_CONTEXT_MINOR_VERSION: *value = 3; break;
    case M64P_GL_CONTEXT_PROFILE_MASK:  *value = M64P_GL_CONTEXT_PROFILE_CORE; break;
    default:                          *value = 0; break;
    }
    return M64ERR_SUCCESS;
}

static void (*g_swap_hook)(void *user) = NULL;
static void *g_swap_hook_user = NULL;
static int g_in_swap_hook = 0;

void wiiu_vidext_set_swap_hook(void (*hook)(void *user), void *user)
{
    g_swap_hook = hook;
    g_swap_hook_user = user;
}

#if defined(RMG_WIIU_PROBES)
/* Diagnostic probe, every 60 frames, called before the swap hook so the hook cannot change what is sampled.
 * It drains the whole GL error queue (logging every flag) before and after a grid of reads across the centre
 * of the viewport, so the errors and pixels belong to the frame GLideN64 just drew. Remove when verified. */
static void vx_log_errors(const char *when, unsigned int frame)
{
    GLenum err;
    unsigned int total = 0;
    char line[160];
    size_t used = 0;

    line[0] = '\0';
    /* Drain the whole queue, log only the first few flags. */
    while ((err = glGetError()) != GL_NO_ERROR) {
        if (total < 8) {
            int n = snprintf(line + used, sizeof(line) - used, " 0x%x", (unsigned int)err);
            if (n > 0 && used + (size_t)n < sizeof(line))
                used += (size_t)n;
        }
        ++total;
    }
    if (total > 0)
        WIIU_VIDEO_LOG("probe swap_n=%u %s errors (%u):%s", frame, when, total, line);
}

static void vx_probe_frame(void)
{
    static unsigned int s_frame = 0;
    const unsigned int frame = s_frame++;
    GLint fb = -1;
    GLint vp[4] = {0, 0, 0, 0};
    int gx, gy;

    if ((frame % 60) != 0)
        return;
    vx_log_errors("before-read", frame);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fb);
    glGetIntegerv(GL_VIEWPORT, vp);
    for (gy = -1; gy <= 1; ++gy) {
        for (gx = -1; gx <= 1; ++gx) {
            unsigned char px[4] = {0, 0, 0, 0};
            const int x = vp[0] + vp[2] / 2 + gx * (vp[2] / 8);
            const int y = vp[1] + vp[3] / 2 + gy * (vp[3] / 8);
            glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
            WIIU_VIDEO_LOG("probe swap_n=%u sample(%d,%d)=%u,%u,%u,%u", frame, x, y, px[0], px[1], px[2], px[3]);
        }
    }
    WIIU_VIDEO_LOG("probe swap_n=%u fb=%d vp=%d,%d,%d,%d", frame, (int)fb, (int)vp[0], (int)vp[1], (int)vp[2],
                   (int)vp[3]);
    vx_log_errors("after-read", frame);
}
#endif

/* Called from VidExt_GL_SwapBuffers after GLideN64 finished the frame, before GX2GL_Present, with the
 * GX2GL context current. The hook may draw GL or present itself, so it can change GL state: nothing here
 * assumes GL state is unchanged when it returns. A hook that calls SwapBuffers again does not re-enter. */
static m64p_error vx_GLSwapBuf(void)
{
#if defined(RMG_WIIU_PROBES)
    vx_probe_frame();
#endif
    if (g_swap_hook != NULL && !g_in_swap_hook) {
        g_in_swap_hook = 1;
        g_swap_hook(g_swap_hook_user);
        g_in_swap_hook = 0;
    }
    return GX2GL_Present() == 0 ? M64ERR_SUCCESS : M64ERR_SYSTEM_FAIL;
}

static m64p_error vx_SetCaption(const char *title)
{
    (void)title;
    return M64ERR_SUCCESS;
}

static m64p_error vx_ToggleFS(void)
{
    return M64ERR_UNSUPPORTED;
}

static m64p_error vx_ResizeWindow(int width, int height)
{
    if (width <= 0 || height <= 0)
        return M64ERR_INPUT_INVALID;
    g_width = width;
    g_height = height;
    return M64ERR_SUCCESS;
}

static uint32_t vx_GLGetDefaultFramebuffer(void)
{
    return 0;
}

static m64p_error vx_VKGetSurface(void **surface, void *instance)
{
    (void)surface; (void)instance;
    return M64ERR_UNSUPPORTED;
}

static m64p_error vx_VKGetInstanceExtensions(const char **extensions[], uint32_t *num)
{
    (void)extensions; (void)num;
    return M64ERR_UNSUPPORTED;
}

void wiiu_vidext_install(void)
{
    /* CoreOverrideVidExt requires every slot to be set, otherwise the core keeps SDL. */
    m64p_video_extension_functions funcs = {
        .Functions = 17,
        .VidExtFuncInit = vx_Init,
        .VidExtFuncQuit = vx_Quit,
        .VidExtFuncListModes = vx_ListModes,
        .VidExtFuncListRates = vx_ListRates,
        .VidExtFuncSetMode = vx_SetMode,
        .VidExtFuncSetModeWithRate = vx_SetModeWithRate,
        .VidExtFuncGLGetProc = vx_GLGetProc,
        .VidExtFuncGLSetAttr = vx_GLSetAttr,
        .VidExtFuncGLGetAttr = vx_GLGetAttr,
        .VidExtFuncGLSwapBuf = vx_GLSwapBuf,
        .VidExtFuncSetCaption = vx_SetCaption,
        .VidExtFuncToggleFS = vx_ToggleFS,
        .VidExtFuncResizeWindow = vx_ResizeWindow,
        .VidExtFuncGLGetDefaultFramebuffer = vx_GLGetDefaultFramebuffer,
        .VidExtFuncInitWithRenderMode = vx_InitWithRenderMode,
        .VidExtFuncVKGetSurface = vx_VKGetSurface,
        .VidExtFuncVKGetInstanceExtensions = vx_VKGetInstanceExtensions,
    };
    m64p_error err = CoreOverrideVidExt(&funcs);
    WIIU_VIDEO_LOG("CoreOverrideVidExt=%d", (int)err);
}
