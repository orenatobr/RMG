// rmg_ui_demo: runs the UI on the Wii U with a scripted input timeline, so every screen can be
// captured in Cemu without a human. The script is read from the SD card (see README.md).
#include <dirent.h>
#include <sys/stat.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include <coreinit/debug.h>
#include <coreinit/time.h>
#include <gl/gl.h>
#include <gx2gl/present.h>
#include <whb/proc.h>
#include <whb/sdcard.h>

#include "rmg_ui/app.hpp"
#include "rmg_ui/input_script.hpp"
#include "rmg_ui/memory_settings_store.hpp"
#include "rmg_ui/rom_source.hpp"

namespace {

constexpr char kRomSubdir[] = "/rmg/ui_test_roms";
constexpr char kScriptSubdir[] = "/rmg/ui_test/script.txt";
constexpr double kFrameReportEvery = 120.0;

// Writes the frame just drawn as raw RGBA8 rows (bottom row first, as glReadPixels returns them) to
// <mount>/rmg/ui_test/shots/<name>.rgba. Host-side tools turn it into a PNG. Returns false on any I/O error.
bool dumpFrame(const std::string &mount, const std::string &name, GLuint source, int width, int height) {
    const std::string dir = mount + "/rmg/ui_test/shots";
    mkdir((mount + "/rmg").c_str(), 0777);
    mkdir((mount + "/rmg/ui_test").c_str(), 0777);
    mkdir(dir.c_str(), 0777);
    const std::size_t bytes = static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u;
    std::vector<uint8_t> pixels(bytes);
    // Drain errors left by earlier calls, so only this read's error is reported.
    while (glGetError() != GL_NO_ERROR) {
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, source);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    const GLenum error = glGetError();
    if (error != GL_NO_ERROR) {
        OSReport("[rmgui] shot %s: glReadPixels glError=0x%x\n", name.c_str(), error);
        return false;
    }
    FILE *file = std::fopen((dir + "/" + name + ".rgba").c_str(), "wb");
    if (!file) {
        OSReport("[rmgui] shot %s: cannot open file\n", name.c_str());
        return false;
    }
    const bool ok = std::fwrite(pixels.data(), 1, bytes, file) == bytes;
    std::fclose(file);
    OSReport("[rmgui] shot %s: %dx%d %s\n", name.c_str(), width, height, ok ? "written" : "write failed");
    return ok;
}

// Host callbacks: the demo only logs them. A real integrator starts and stops emulation here.
class DemoHost final : public rmg_ui::UiHost {
  public:
    // Stand-in for the emulator's last frame, returned to the UI as the in-game backdrop.
    unsigned int gameFrameTexture() const override { return gameFrame; }
    unsigned int gameFrame = 0;

    void onLaunchRom(const std::string &path) override { OSReport("[rmgui] host: launch %s\n", path.c_str()); }
    void onResume() override { OSReport("[rmgui] host: resume\n"); }
    void onReset() override { OSReport("[rmgui] host: reset\n"); }
    void onSaveState(int slot) override { OSReport("[rmgui] host: save slot %d\n", slot); }
    void onLoadState(int slot) override { OSReport("[rmgui] host: load slot %d\n", slot); }
    void onCloseGame() override { OSReport("[rmgui] host: close game\n"); }
    void onExit() override { OSReport("[rmgui] host: exit\n"); }
    void onUiSound(rmg_ui::UiSound sound) override { (void)sound; }
};

// Lists a real SD directory. Names come from the card, so the UI library filters and bounds them.
class SdRomSource final : public rmg_ui::RomSource {
  public:
    std::vector<rmg_ui::DirEntry> list(const std::string &dir) override {
        std::vector<rmg_ui::DirEntry> out;
        DIR *handle = opendir(dir.c_str());
        if (handle == nullptr) {
            OSReport("[rmgui] cannot open %s\n", dir.c_str());
            return out;
        }
        while (dirent *entry = readdir(handle)) {
            const std::string name(entry->d_name, strnlen(entry->d_name, rmg_ui::kMaxNameLength + 1));
            if (name.empty() || name == "." || name == "..") continue;
            struct stat st;
            const std::string path = dir + "/" + name;
            if (stat(path.c_str(), &st) != 0) continue;
            rmg_ui::DirEntry item;
            item.name = name;
            item.isDirectory = S_ISDIR(st.st_mode);
            item.sizeBytes = item.isDirectory ? 0 : static_cast<uint64_t>(st.st_size);
            out.push_back(item);
            if (out.size() >= 512) break;
        }
        closedir(handle);
        return out;
    }
};

// Reads a script file with a hard size limit. Returns false if it is missing or too large.
bool readScript(const std::string &path, std::string *out) {
    std::FILE *f = std::fopen(path.c_str(), "rb");
    if (f == nullptr) return false;
    std::vector<char> buf(rmg_ui::kMaxScriptBytes + 1);
    const std::size_t n = std::fread(buf.data(), 1, buf.size(), f);
    std::fclose(f);
    if (n > rmg_ui::kMaxScriptBytes) return false;
    out->assign(buf.data(), n);
    return true;
}

// Applies one "goto" step to the app.
void gotoScreen(rmg_ui::App &app, const std::string &name) {
    using rmg_ui::ScreenId;
    if (name == "splash") app.setRoot(ScreenId::kSplash);
    else if (name == "menu") app.setRoot(ScreenId::kMainMenu);
    else if (name == "browser") { app.setRoot(ScreenId::kMainMenu); app.open(ScreenId::kBrowser); }
    else if (name == "settings") { app.setRoot(ScreenId::kMainMenu); app.open(ScreenId::kSettings, 0); }
    else if (name == "settings_audio") { app.setRoot(ScreenId::kMainMenu); app.open(ScreenId::kSettings, 1); }
    else if (name == "settings_input") { app.setRoot(ScreenId::kMainMenu); app.open(ScreenId::kSettings, 2); }
    else if (name == "settings_menu") { app.setRoot(ScreenId::kMainMenu); app.open(ScreenId::kSettings, 3); }
    else if (name == "game_settings") { app.setRoot(ScreenId::kMainMenu); app.open(ScreenId::kSettings, 100); }
    else if (name == "controls") { app.setRoot(ScreenId::kMainMenu); app.open(ScreenId::kSettings, 2); app.open(ScreenId::kControls, 0); }
    else if (name == "credits") { app.setRoot(ScreenId::kMainMenu); app.open(ScreenId::kCredits); }
    else if (name == "ingame") app.openInGameMenu();
    else if (name == "ingame_plain") app.setRoot(ScreenId::kInGame);
    else if (name == "save_plain") { app.setRoot(ScreenId::kMainMenu); app.open(ScreenId::kSaveState); }
    else if (name == "save") { app.openInGameMenu(); app.open(ScreenId::kSaveState); }
    else if (name == "load") { app.openInGameMenu(); app.open(ScreenId::kLoadState); }
    else if (name == "dialog") { app.setRoot(ScreenId::kMainMenu); app.showConfirm("Reset game?", "Power-cycles the running game. Unsaved progress is lost.", "Reset", []() {}); }
    else if (name == "capture") { app.setRoot(ScreenId::kMainMenu); app.showCapture("Bind A", "Press a GamePad button for this control. B cancels.", [](uint32_t) {}); }
    else if (name == "toast") { app.setRoot(ScreenId::kMainMenu); app.showToast("Saved to slot 2"); }
    else OSReport("[rmgui] script: unknown screen '%s'\n", name.c_str());
}

}  // namespace

int main() {
    WHBProcInit();
    const bool sdOk = WHBMountSdCard();
    const std::string mount = sdOk ? WHBGetSdCardMountPath() : "/vol/external01";
    OSReport("[rmgui] sd card %s at %s\n", sdOk ? "mounted" : "NOT mounted", mount.c_str());

    GX2GL_Context ctx = GX2GL_CreateContext();
    if (!ctx) {
        OSReport("[rmgui] FAIL: GX2GL_CreateContext\n");
        return 1;
    }
    GLint viewport[4] = {0, 0, 1280, 720};
    glGetIntegerv(GL_VIEWPORT, viewport);
    OSReport("[rmgui] GL_VERSION=%s viewport=%d,%d,%d,%d\n", reinterpret_cast<const char *>(glGetString(GL_VERSION)),
             viewport[0], viewport[1], viewport[2], viewport[3]);

    // Offscreen RGBA8 target with the TV size, used for screenshots (the default framebuffer reads back as clear color).
    GLuint shotTexture = 0;
    GLuint shotTarget = 0;
    glGenTextures(1, &shotTexture);
    glBindTexture(GL_TEXTURE_2D, shotTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, viewport[2], viewport[3], 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glGenFramebuffers(1, &shotTarget);
    glBindFramebuffer(GL_FRAMEBUFFER, shotTarget);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, shotTexture, 0);
    const GLenum shotStatus = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    OSReport("[rmgui] shot target status=0x%x\n", shotStatus);

    // No stand-in game frame: the in-game backdrop falls back to the solid dim background (host returns 0).
    DemoHost host;
    rmg_ui::MemorySettingsStore settings;
    SdRomSource roms;
    rmg_ui::App app(host, settings, roms);
    app.setRomRoot(mount + kRomSubdir);
    if (!app.init(viewport[2], viewport[3])) {
        OSReport("[rmgui] FAIL: app init\n");
        return 1;
    }

    // Script: optional. Without it the demo starts at the splash screen and keeps running.
    rmg_ui::ScriptParseResult script;
    std::string text;
    if (readScript(mount + kScriptSubdir, &text)) {
        script = rmg_ui::parseInputScript(text);
        OSReport("[rmgui] script: %s, %zu steps\n", script.ok ? "ok" : script.error.c_str(), script.steps.size());
    } else {
        OSReport("[rmgui] script: none, starting at the splash screen\n");
        app.setRoot(rmg_ui::ScreenId::kSplash);
    }
    std::size_t next = 0;
    std::string pendingShot;

    OSTime last = OSGetSystemTime();
    OSTime start = last;
    double accumMs = 0.0;
    double maxMs = 0.0;
    int frames = 0;
    while (WHBProcIsRunning()) {
        const OSTime now = OSGetSystemTime();
        const float dt = static_cast<float>(OSTicksToMicroseconds(now - last)) / 1e6f;
        last = now;
        const float elapsed = static_cast<float>(OSTicksToMicroseconds(now - start)) / 1e6f;

        rmg_ui::InputState input;
        while (script.ok && next < script.steps.size() && script.steps[next].atSeconds <= elapsed) {
            const rmg_ui::ScriptStep &step = script.steps[next++];
            switch (step.command) {
                case rmg_ui::ScriptCommand::kTap:
                    input.buttons |= step.buttonMask;
                    break;
                case rmg_ui::ScriptCommand::kTouch:
                    input.touchDown = true;
                    input.touchX = step.x;
                    input.touchY = step.y;
                    break;
                case rmg_ui::ScriptCommand::kGoto:
                    gotoScreen(app, step.text);
                    break;
                case rmg_ui::ScriptCommand::kLog:
                    OSReport("[rmgui] script log: %s\n", step.text.c_str());
                    // "log shot NAME" dumps the next drawn frame, see dumpFrame().
                    if (step.text.rfind("shot ", 0) == 0) pendingShot = step.text.substr(5);
                    if (step.text == "trace on") app.setRendererTrace(true);
                    if (step.text == "trace off") app.setRendererTrace(false);
                    if (step.text == "attribs once") app.setRendererPerSubmitAttribs(false);
                    if (step.text == "attribs per-submit") app.setRendererPerSubmitAttribs(true);
                    break;
            }
        }

        const OSTime frameStart = OSGetSystemTime();
        // A shot frame renders into the offscreen target, is read back, then the same state is presented normally.
        const bool shot = !pendingShot.empty();
        if (shot) app.setRenderTarget(shotTarget);
        app.frame(input, dt);
        if (shot) {
            dumpFrame(mount, pendingShot, shotTarget, viewport[2], viewport[3]);
            pendingShot.clear();
            app.setRenderTarget(0);
            app.frame(rmg_ui::InputState{}, 0.0f);
        }
        GX2GL_Present();
        const double ms = static_cast<double>(OSTicksToMicroseconds(OSGetSystemTime() - frameStart)) / 1000.0;
        accumMs += ms;
        if (ms > maxMs) maxMs = ms;
        if (++frames % static_cast<int>(kFrameReportEvery) == 0) {
            const double avg = accumMs / kFrameReportEvery;
            OSReport("[rmgui] fps avg=%.2fms (%.1f fps) max=%.2fms glError=0x%x\n", avg, 1000.0 / avg, maxMs,
                     glGetError());
            accumMs = 0.0;
            maxMs = 0.0;
        }
    }
    app.shutdown();
    GX2GL_DeleteContext(ctx);
    WHBUnmountSdCard();
    WHBProcShutdown();
    return 0;
}
