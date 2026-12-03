// RMG for Wii U: application entry point. One GL context is shared by the menu UI and the emulator video.
#include <coreinit/debug.h>
#include <coreinit/time.h>
#include <gx2gl/present.h>
#include <sys/stat.h>
#include <whb/gfx.h>
#include <whb/proc.h>
#include <whb/sdcard.h>

#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>

#include "WiiU/audio/wiiu_audio.hpp"
#include "WiiU/input/wiiu_input.hpp"
#include "WiiU/rmgcore/wiiu_registry.h"
#include "WiiU/video/video_plugins.h"
#include "app/core_settings_store.hpp"
#include "app/emulator_host.hpp"
#include "app/sd_rom_source.hpp"
#include "app/ui_input.hpp"
#include "app/watchdog.hpp"
#include "GLideN64_custom_ini.h"
#include "mupen64plus_ini.h"
#include "Callback.hpp"
#include "Core.hpp"
#include "Directories.hpp"
#include "Error.hpp"
#include "Plugins.hpp"
#include "rmg_ui/app.hpp"

namespace {

// ROMs live on the SD card next to the other RMG data (Directories.cpp uses the same root).
constexpr const char *kRomDirectory = "wiiu/apps/RMG/roms";

// Registers every statically linked library under the file name RMG-Core looks for.
bool registerLibraries() {
    return wiiu_register_library("mupen64plus.so", wiiu_core_symbols) &&
           wiiu_register_library("mupen64plus-video-GLideN64.so",
                                 reinterpret_cast<const wiiu_symbol *>(wiiu_gliden64_table)) &&
           wiiu_register_library("mupen64plus-rsp-hle.so",
                                 reinterpret_cast<const wiiu_symbol *>(wiiu_rsp_hle_table)) &&
           wiiu_register_library("RMG-Audio.so", wiiu_rmg_audio_table) &&
           wiiu_register_library("RMG-Input.so", wiiu_rmg_input_table);
}

// The core and GLideN64 look their per game files up in the shared data directory on the SD card. They are embedded in
// the executable and written there, so the .rpx works on its own. Without the ROM database every game is "unknown":
// Banjo-Tooie then gets a 4 kbit EEPROM and stops at "NO CONTROLLER".
void installSharedFile(const char *name, const uint8_t *data, std::size_t size) {
    const std::filesystem::path path = CoreGetSharedDataDirectory() / name;
    std::error_code error;
    // ponytail: an unchanged size means an unchanged file, compare the contents if a release ever keeps the size.
    if (std::filesystem::file_size(path, error) == size && !error)
        return;
    std::filesystem::create_directories(path.parent_path(), error);
    FILE *file = std::fopen(path.c_str(), "wb");
    bool written = file != nullptr && std::fwrite(data, 1, size, file) == size;
    if (file != nullptr)
        written = std::fclose(file) == 0 && written;
    OSReport("[app] %s %s\n", path.c_str(), written ? "written" : "could not be written");
}

float secondsSince(OSTime *last) {
    const OSTime now = OSGetTime();
    const float dt = static_cast<float>(OSTicksToMicroseconds(now - *last)) / 1.0e6f;
    *last = now;
    return dt;
}

}  // namespace

int main() {
    // Diagnostic: atomic reference counting must work here. A spin in lwarx/stwcx. inside shared_ptr was seen
    // in the GLideN64 command pool, this tells whether it is specific to that code or general.
    {
        auto first = std::make_shared<int>(1);
        auto second = first;
        OSReport("[app] shared_ptr selftest ok, use_count=%ld\n", static_cast<long>(first.use_count()));
    }
    // gx2gl owns WHBProc and WHBGfx, creating the context initializes both.
    GX2GL_Context gl = GX2GL_CreateContext();
    if (gl == nullptr) {
        OSReport("[app] FAIL: GX2GL_CreateContext\n");
        return 1;
    }
    if (!WHBMountSdCard()) {
        OSReport("[app] FAIL: cannot mount the SD card\n");
        return 1;
    }
    installSharedFile("mupen64plus.ini", mupen64plus_ini, mupen64plus_ini_size);
    installSharedFile("GLideN64.custom.ini", GLideN64_custom_ini, GLideN64_custom_ini_size);
    if (!registerLibraries()) {
        OSReport("[app] FAIL: cannot register the static libraries\n");
        return 1;
    }
    // Forward core messages and state changes to the log, they are the main source of diagnostics.
    CoreSetupCallbacks(
        [](CoreDebugMessageType type, std::string context, std::string message) {
            OSReport("[core:%d] %s: %s\n", static_cast<int>(type), context.c_str(), message.c_str());
        },
        [](CoreStateCallbackType type, int value) {
            OSReport("[core-state] type=%d value=%d\n", static_cast<int>(type), value);
        });
    if (!CoreInit()) {
        OSReport("[app] FAIL: CoreInit\n");
        return 1;
    }

    wiiu_app::CoreSettingsStore settings;
    settings.applyDefaults();

    wiiu_vidext_set_context(gl);
    wiiu_vidext_install();

    // Load the configured plugins once, like the RMG GUI does at startup. CoreStartEmulation only applies the
    // per-game overrides, so without this the first game start finds no plugin hooked and fails.
    if (!CoreApplyPluginSettings())
        OSReport("[app] CoreApplyPluginSettings failed: %s\n", CoreGetError().c_str());

    const std::string romRoot = std::string(WHBGetSdCardMountPath()) + "/" + kRomDirectory;
    mkdir(romRoot.c_str(), 0777);

    wiiu_app::UiInput input;
    wiiu_app::SdRomSource roms;
    wiiu_app::EmulatorHost host(settings, input);
    rmg_ui::App app(host, settings, roms);
    host.attach(&app);

    const GX2ColorBuffer *tv = WHBGfxGetTVColourBuffer();
    if (!app.init(static_cast<int>(tv->surface.width), static_cast<int>(tv->surface.height))) {
        OSReport("[app] FAIL: UI init\n");
        return 1;
    }
    app.setRomRoot(romRoot);
    app.setRoot(rmg_ui::ScreenId::kSplash);
    // Optional test script on the SD card, see script_driver.hpp. Absent in normal use.
    input.script().load(std::string(WHBGetSdCardMountPath()) + "/wiiu/apps/RMG/ui_script.txt");
    // Optional button script for player 1 inside a game, see wiiu_input.hpp. Absent in normal use.
    const std::string padScript = std::string(WHBGetSdCardMountPath()) + "/wiiu/apps/RMG/pad_script.txt";
    struct stat padScriptStat{};
    if (stat(padScript.c_str(), &padScriptStat) == 0)
        wiiu_input::LoadScript(padScript);
    wiiu_vidext_set_swap_hook(&wiiu_app::EmulatorHost::swapHook, &host);

    wiiu_app::watchdog::start();
    OSTime last = OSGetTime();
    unsigned uiFrames = 0;
    while (WHBProcIsRunning() && !host.exitRequested()) {
        wiiu_app::watchdog::kick();
        if (++uiFrames % 300 == 0)
            OSReport("[app] ui frame %u\n", uiFrames);
        app.frame(input.poll(), secondsSince(&last));
        GX2GL_Present();

        std::string rom;
        if (host.takePendingRom(&rom)) {
            host.runGame(rom);
            app.setInGame(false);
            app.setRoot(rmg_ui::ScreenId::kMainMenu);
            last = OSGetTime();
        }
    }

    app.shutdown();
    CoreShutdown();
    WHBUnmountSdCard();
    GX2GL_DeleteContext(gl);
    return 0;
}
