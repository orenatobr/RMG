/* Video harness: boots a ROM through the mupen64plus core with the RSP HLE plugin, GLideN64 (gx2gl
 * backed through the VidExt override) and dummy audio and input. It stops after a number of VI frames and
 * logs the VI rate. GLideN64's UpdateScreen is wrapped only to count VIs. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <coreinit/debug.h>
#include <coreinit/time.h>
#include <whb/proc.h>
#include <whb/sdcard.h>
#include <gl/gl.h>

#include "api/m64p_config.h"
#include "api/m64p_frontend.h"
#include "api/m64p_plugin.h"
#include "api/m64p_types.h"
#include "api/m64p_vidext.h"
#include "main/version.h"

#include "video/video_plugins.h"

#ifndef VIDEO_BOOT_ROM
#define VIDEO_BOOT_ROM "rmg/roms/video_bk.z64"
#endif
#ifndef VIDEO_BOOT_STOP_AFTER_VIS
#define VIDEO_BOOT_STOP_AFTER_VIS 600u
#endif

#define GFX_TABLE_MAX 64

static OSTime g_start;
static volatile unsigned int g_vi_count;
static m64p_function g_gliden_update_screen;
static struct wiiu_plugin_entry g_gfx_table[GFX_TABLE_MAX];

static void debug_cb(void *context, int level, const char *message)
{
    (void)context;
    OSReport("[core:%d] %s\n", level, message);
}

static void state_cb(void *context, m64p_core_param param, int value)
{
    (void)context;
    OSReport("[state] param=%d value=%d\n", (int)param, value);
}

/* VI counter: forwards to the real GLideN64 UpdateScreen. */
static void vi_UpdateScreen(void)
{
    unsigned int n = ++g_vi_count;
    if (n <= 2)
        OSReport("[boot] UpdateScreen #%u enter\n", n);
    ((void (*)(void))g_gliden_update_screen)();
    if (n <= 2)
        OSReport("[boot] UpdateScreen #%u leave\n", n);
    if (n % 60 == 0) {
        double secs = (double)OSTicksToMilliseconds(OSGetTime() - g_start) / 1000.0;
        OSReport("[vi] %u vi (%.1f VI/s avg)\n", n, secs > 0 ? (double)n / secs : 0.0);
    }
    if (n >= VIDEO_BOOT_STOP_AFTER_VIS)
        CoreDoCommand(M64CMD_STOP, 0, NULL);
}

/* Copies the GLideN64 table and replaces UpdateScreen with the counting wrapper. */
static int build_gfx_table(void)
{
    size_t i = 0;
    const struct wiiu_plugin_entry *e;

    for (e = wiiu_gliden64_table; e->name != NULL && i < GFX_TABLE_MAX - 1; ++e, ++i) {
        g_gfx_table[i] = *e;
        if (strcmp(e->name, "UpdateScreen") == 0) {
            g_gliden_update_screen = e->addr;
            g_gfx_table[i].addr = (m64p_function)vi_UpdateScreen;
        }
    }
    g_gfx_table[i].name = NULL;
    g_gfx_table[i].addr = NULL;
    return g_gliden_update_screen != NULL;
}

static void *read_file(const char *path, long *size_out)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    void *buf = malloc((size_t)size);
    if (buf && fread(buf, 1, (size_t)size, f) != (size_t)size) {
        free(buf);
        buf = NULL;
    }
    fclose(f);
    *size_out = size;
    return buf;
}

int main(void)
{
    WHBProcInit();
    if (!WHBMountSdCard()) {
        OSReport("[boot] FAIL: cannot mount SD card\n");
        return 1;
    }
    char base[256], rom_path[300], cfg[300], data[300];
    snprintf(base, sizeof(base), "%s", WHBGetSdCardMountPath());
    snprintf(rom_path, sizeof(rom_path), "%s/%s", base, VIDEO_BOOT_ROM);
    snprintf(cfg, sizeof(cfg), "%s/rmg/config/", base);
    snprintf(data, sizeof(data), "%s/rmg/data/", base);
    OSReport("[boot] sd=%s rom=%s\n", base, rom_path);

    m64p_error err = CoreStartup(FRONTEND_API_VERSION, cfg, data, NULL, debug_cb, NULL, state_cb);
    OSReport("[boot] CoreStartup=%d\n", (int)err);
    if (err != M64ERR_SUCCESS)
        return 1;

    long size = 0;
    void *rom = read_file(rom_path, &size);
    if (!rom) {
        OSReport("[boot] FAIL: cannot read ROM\n");
        return 1;
    }
    OSReport("[boot] ROM read, %d bytes\n", (int)size);

    m64p_handle core_cfg = NULL;
    int emu = 1; /* 1 = cached interpreter */
    ConfigOpenSection("Core", &core_cfg);
    ConfigSetParameter(core_cfg, "R4300Emulator", M64TYPE_INT, &emu);

    err = CoreDoCommand(M64CMD_ROM_OPEN, (int)size, rom);
    OSReport("[boot] ROM_OPEN=%d\n", (int)err);
    free(rom);
    if (err != M64ERR_SUCCESS)
        return 1;

    /* Video: GL context from gx2gl through the VidExt override. */
    wiiu_vidext_install();
    err = VidExt_Init();
    OSReport("[boot] VidExt_Init=%d\n", (int)err);
    err = VidExt_SetVideoMode(640, 480, 32, M64VIDEO_WINDOWED, 0);
    OSReport("[boot] VidExt_SetVideoMode=%d GL_VERSION=%s\n", (int)err, (const char *)glGetString(GL_VERSION));

    /* The frontend, not the core, calls PluginStartup of each plugin. */
    err = wiiu_plugin_startup(wiiu_rsp_hle_table, NULL, debug_cb);
    OSReport("[boot] rsp-hle PluginStartup=%d\n", (int)err);
    err = wiiu_plugin_startup(wiiu_gliden64_table, NULL, debug_cb);
    OSReport("[boot] gliden64 PluginStartup=%d\n", (int)err);
    if (!build_gfx_table()) {
        OSReport("[boot] FAIL: GLideN64 table has no UpdateScreen\n");
        return 1;
    }

    /* The core requires GFX, AUDIO, INPUT, then RSP (it warns "attached in wrong order" otherwise). */
    OSReport("[boot] attach gfx(gliden64)=%d\n", (int)CoreAttachPlugin(M64PLUGIN_GFX, (m64p_dynlib_handle)g_gfx_table));
    OSReport("[boot] attach audio dummy=%d\n", (int)CoreAttachPlugin(M64PLUGIN_AUDIO, NULL));
    OSReport("[boot] attach input dummy=%d\n", (int)CoreAttachPlugin(M64PLUGIN_INPUT, NULL));
    OSReport("[boot] attach rsp(hle)=%d\n", (int)CoreAttachPlugin(M64PLUGIN_RSP, (m64p_dynlib_handle)wiiu_rsp_hle_table));

    g_start = OSGetTime();
    err = CoreDoCommand(M64CMD_EXECUTE, 0, NULL);
    OSReport("[boot] EXECUTE returned %d, %u vi\n", (int)err, g_vi_count);
    CoreShutdown();
    WHBUnmountSdCard();
    return 0;
}
