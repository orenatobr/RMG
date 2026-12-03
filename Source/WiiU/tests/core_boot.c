/* Milestone 1 harness: boots a ROM through the mupen64plus core with the built-in dummy plugins
 * and stops after a number of VI frames. Proves the big-endian PowerPC core build runs. */
#include <stdio.h>
#include <stdlib.h>

#include <coreinit/debug.h>
#include <coreinit/time.h>
#include <whb/proc.h>
#include <whb/sdcard.h>

#include "api/m64p_config.h"
#include "api/m64p_frontend.h"
#include "api/m64p_plugin.h"
#include "api/m64p_types.h"
#include "main/version.h"

#define ROM_PATH "rmg/roms/rom.z64"
#define STOP_AFTER_VIS 600u

static OSTime g_start;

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

/* ---- Minimal statically linked video plugin: counts VI updates (one UpdateScreen per VI). ----
 * It is registered through a {name, address} table, the same mechanism the real plugins will use. */
static volatile unsigned int g_vi_count;

static m64p_error gfx_PluginStartup(m64p_dynlib_handle core, void *ctx, void (*dbg)(void *, int, const char *))
{
    (void)core; (void)ctx; (void)dbg;
    return M64ERR_SUCCESS;
}
static m64p_error gfx_PluginShutdown(void) { return M64ERR_SUCCESS; }
static m64p_error gfx_PluginGetVersion(m64p_plugin_type *type, int *ver, int *apiver, const char **name, int *caps)
{
    if (type) *type = M64PLUGIN_GFX;
    if (ver) *ver = 0x010000;
    if (apiver) *apiver = 0x020200;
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
    unsigned int n = ++g_vi_count;
    if (n % 60 == 0) {
        double secs = (double)OSTicksToMilliseconds(OSGetTime() - g_start) / 1000.0;
        OSReport("[vi] %u (%.1f VI/s avg)\n", n, secs > 0 ? (double)n / secs : 0.0);
    }
    if (n >= STOP_AFTER_VIS)
        CoreDoCommand(M64CMD_STOP, 0, NULL);
}
static void gfx_ViStatusChanged(void) {}
static void gfx_ViWidthChanged(void) {}
static void gfx_ReadScreen2(void *dest, int *width, int *height, int front) { (void)dest; (void)front; if (width) *width = 0; if (height) *height = 0; }
static void gfx_SetRenderingCallback(void (*cb)(int)) { (void)cb; }
static void gfx_ResizeVideoOutput(int w, int h) { (void)w; (void)h; }
static void gfx_FBRead(unsigned int addr) { (void)addr; }
static void gfx_FBWrite(unsigned int addr, unsigned int size) { (void)addr; (void)size; }
static void gfx_FBGetFrameBufferInfo(void *p) { (void)p; }

#define ENTRY(n) { #n, (m64p_function)gfx_##n }
static const struct { const char *name; m64p_function addr; } g_gfx_table[] = {
    ENTRY(PluginStartup), ENTRY(PluginShutdown), ENTRY(PluginGetVersion), ENTRY(ChangeWindow),
    ENTRY(InitiateGFX), ENTRY(MoveScreen), ENTRY(ProcessDList), ENTRY(ProcessRDPList), ENTRY(RomOpen),
    ENTRY(RomClosed), ENTRY(ShowCFB), ENTRY(UpdateScreen), ENTRY(ViStatusChanged), ENTRY(ViWidthChanged),
    ENTRY(ReadScreen2), ENTRY(SetRenderingCallback), ENTRY(ResizeVideoOutput), ENTRY(FBRead), ENTRY(FBWrite),
    ENTRY(FBGetFrameBufferInfo),
    { NULL, NULL },
};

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
    snprintf(rom_path, sizeof(rom_path), "%s/%s", base, ROM_PATH);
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

    OSReport("[boot] attach gfx(counter)=%d\n", (int)CoreAttachPlugin(M64PLUGIN_GFX, (m64p_dynlib_handle)g_gfx_table));
    for (int t = M64PLUGIN_RSP; t <= M64PLUGIN_INPUT; ++t)
        if (t != M64PLUGIN_GFX)
            OSReport("[boot] attach dummy plugin %d = %d\n", t, (int)CoreAttachPlugin((m64p_plugin_type)t, NULL));

    g_start = OSGetTime();
    err = CoreDoCommand(M64CMD_EXECUTE, 0, NULL);
    OSReport("[boot] EXECUTE returned %d\n", (int)err);
    CoreShutdown();
    WHBUnmountSdCard();
    return 0;
}
