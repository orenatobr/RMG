#include "app/emulator_host.hpp"

#include <coreinit/debug.h>
#include <coreinit/time.h>
#include <gl/gl.h>
#include <gx2gl/present.h>
#include <whb/gfx.h>
#include <whb/proc.h>

#include <filesystem>

#include "Cheats.hpp"
#include "app/watchdog.hpp"
#include "Emulation.hpp"
#include "Plugins.hpp"
#include "Rom.hpp"
#include "Error.hpp"
#include "SaveState.hpp"

namespace wiiu_app {

void EmulatorHost::onLaunchRom(const std::string &path) {
    // Called from inside App::frame, so only remember the request. The main loop starts the game.
    pendingRom_ = path;
}

bool EmulatorHost::takePendingRom(std::string *path) {
    if (pendingRom_.empty())
        return false;
    *path = std::move(pendingRom_);
    pendingRom_.clear();
    return true;
}

void EmulatorHost::onReset() {
    CoreResetEmulation(false);
    menuResult_ = MenuResult::kResume;
}

void EmulatorHost::onSaveState(int slot) {
    CoreSetSaveStateSlot(slot);
    if (CoreSaveState() && app_ != nullptr) {
        app_->markSlot(slot, true);
        app_->showToast("State saved");
    }
    menuResult_ = MenuResult::kResume;
}

void EmulatorHost::onLoadState(int slot) {
    CoreSetSaveStateSlot(slot);
    if (CoreLoadSaveState() && app_ != nullptr)
        app_->showToast("State loaded");
    menuResult_ = MenuResult::kResume;
}

void EmulatorHost::onExit() {
    exitRequested_ = true;
    menuResult_ = MenuResult::kExit;
}

namespace {

// Runs the launch steps of CoreStartEmulation one by one and logs each result with the core error. Used only
// after a failed start, to tell which step failed, since several of them do not set an error message.
void logLaunchDiagnostics(const std::string &path) {
    auto step = [](const char *name, bool ok) {
        OSReport("[app] diag %-28s %s%s%s\n", name, ok ? "ok" : "FAILED", ok ? "" : ": ",
                 ok ? "" : CoreGetError().c_str());
        return ok;
    };
    if (!step("CoreOpenRom", CoreOpenRom(path)))
        return;
    const bool applied = step("CoreApplyRomPluginSettings", CoreApplyRomPluginSettings());
    const bool ready = applied && step("CoreArePluginsReady", CoreArePluginsReady());
    const bool attached = ready && step("CoreAttachPlugins", CoreAttachPlugins());
    if (attached) {
        step("CoreApplyCheats", CoreApplyCheats());
        CoreClearCheats();
        CoreDetachPlugins();
    }
    CoreApplyPluginSettings();
    CoreCloseRom();
}

}  // namespace

namespace {

// Diagnostic: samples a grid of pixels of the default framebuffer right before it is presented and logs how many
// are not black. Tells "the plugin drew nothing" apart from "it drew, but the picture does not reach the screen".
void logFramebufferSample(unsigned frame) {
    const GX2ColorBuffer *tv = WHBGfxGetTVColourBuffer();
    if (tv == nullptr)
        return;
    const int width = static_cast<int>(tv->surface.width);
    const int height = static_cast<int>(tv->surface.height);
    constexpr int kColumns = 6;
    constexpr int kRows = 4;
    int nonBlack = 0;
    unsigned brightest = 0;
    for (int row = 1; row <= kRows; ++row) {
        for (int column = 1; column <= kColumns; ++column) {
            GLubyte pixel[4] = {0, 0, 0, 0};
            glReadPixels(column * width / (kColumns + 1), row * height / (kRows + 1), 1, 1, GL_RGBA,
                         GL_UNSIGNED_BYTE, pixel);
            const unsigned level = pixel[0] + pixel[1] + pixel[2];
            if (level != 0)
                ++nonBlack;
            if (level > brightest)
                brightest = level;
        }
    }
    OSReport("[app] frame %u framebuffer %dx%d: %d/%d sampled pixels not black, brightest sum %u, glError 0x%x\n",
             frame, width, height, nonBlack, kColumns * kRows, brightest, static_cast<unsigned>(glGetError()));
}

}  // namespace

bool EmulatorHost::runGame(const std::string &path) {
    settings_.applyVideoSettings();
    frames_ = 0;
    previousButtons_ = 0;
    gameRunning_ = true;
    OSReport("[app] starting %s\n", path.c_str());
    const bool ok = CoreStartEmulation(path, "");
    gameRunning_ = false;
    OSReport("[app] emulation ended ok=%d\n", ok ? 1 : 0);
    if (!ok) {
        OSReport("[app] core error: %s\n", CoreGetError().c_str());
        logLaunchDiagnostics(path);
    }
    return ok;
}

void EmulatorHost::swapHook(void *self) {
    static_cast<EmulatorHost *>(self)->onFrame();
}

void EmulatorHost::onFrame() {
    if (!gameRunning_)
        return;
    watchdog::kick();
    // Keep the HOME menu and foreground/background handling alive while the emulator owns the thread.
    if (!WHBProcIsRunning()) {
        exitRequested_ = true;
        CoreStopEmulation();
        return;
    }
    if (frames_++ == 0)
        settings_.applyAudioSettings();
    // Progress marker: proves the emulator keeps presenting frames (one swap per emulated VI).
    if (frames_ % 120 == 0) {
        OSReport("[app] emulated frame %u\n", frames_);
        logFramebufferSample(frames_);
    }

    const rmg_ui::InputState input = input_.poll();
    const unsigned pressed = input.buttons & ~previousButtons_;
    previousButtons_ = input.buttons;
    // Select (MINUS on the GamePad and Pro Controller) opens the in-game menu.
    if ((pressed & rmg_ui::kButtonSelect) != 0 && app_ != nullptr)
        runInGameMenu();
}

// Copies the frame the game just drew into the default framebuffer, so the menu can show it frozen behind itself. The
// GL bindings are restored because the video plugin caches them.
void EmulatorHost::captureGameFrame() {
    const GX2ColorBuffer *tv = WHBGfxGetTVColourBuffer();
    if (tv == nullptr)
        return;
    GLint texture = 0;
    GLint readFramebuffer = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFramebuffer);
    if (gameFrame_ == 0)
        glGenTextures(1, &gameFrame_);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, gameFrame_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glCopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 0, 0, static_cast<GLsizei>(tv->surface.width),
                     static_cast<GLsizei>(tv->surface.height), 0);
    OSReport("[app] game frame copied for the menu, glError 0x%x\n", static_cast<unsigned>(glGetError()));
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texture));
    glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readFramebuffer));
}

// A slot is used when its state file exists, which also holds after a restart and differs per game.
void EmulatorHost::refreshSaveSlots() {
    for (int slot = 0; slot < rmg_ui::kSaveSlotCount; ++slot) {
        std::filesystem::path path;
        std::error_code error;
        app_->markSlot(slot, CoreGetSaveStatePath(slot, path) && std::filesystem::is_regular_file(path, error));
    }
}

void EmulatorHost::runInGameMenu() {
    captureGameFrame();
    CorePauseEmulation();
    menuResult_ = MenuResult::kNone;
    refreshSaveSlots();
    app_->setOverlay(true);
    app_->openInGameMenu();

    OSTime last = OSGetTime();
    while (menuResult_ == MenuResult::kNone) {
        if (!WHBProcIsRunning()) {
            exitRequested_ = true;
            menuResult_ = MenuResult::kExit;
            break;
        }
        const OSTime now = OSGetTime();
        const float dt = static_cast<float>(OSTicksToMicroseconds(now - last)) / 1.0e6f;
        last = now;
        app_->frame(input_.poll(), dt);
        GX2GL_Present();
    }

    app_->setOverlay(false);
    app_->resumeGame();
    // Swallow the buttons still held from the menu so they do not retrigger or reach the game.
    previousButtons_ = input_.poll().buttons;
    finishMenuResult(menuResult_);
}

void EmulatorHost::finishMenuResult(MenuResult result) {
    switch (result) {
    case MenuResult::kResume:
    case MenuResult::kNone:
        CoreResumeEmulation();
        break;
    case MenuResult::kCloseGame:
    case MenuResult::kExit:
        // Stop while paused, then resume so the core notices the stop request.
        CoreStopEmulation();
        CoreResumeEmulation();
        break;
    }
}

}  // namespace wiiu_app
