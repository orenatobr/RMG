// Implementation of the App: frame loop, input routing, dialogs, toasts and navigation.
#include "rmg_ui/app.hpp"

#include <algorithm>
#include <cstdint>
#include <sstream>
#include <utility>
#include <vector>

#include <coreinit/debug.h>
#include <gl/gl.h>

#include "rmg_ui/font_data.hpp"
#include "rmg_ui/shapes.hpp"

namespace rmg_ui {
namespace {

// Buttons that auto-repeat while held (the D-pad, the stick and the shoulder buttons).
constexpr uint32_t kRepeatMask = kButtonUp | kButtonDown | kButtonLeft | kButtonRight | kButtonL | kButtonR;
constexpr float kRepeatDelay = 0.40f;
constexpr float kRepeatInterval = 0.10f;
constexpr float kStickThreshold = 0.6f;
constexpr std::size_t kMaxToasts = 3;

std::unique_ptr<Screen> makeScreenFor(ScreenId id, int arg) {
    switch (id) {
        case ScreenId::kSplash:
            return makeSplashScreen();
        case ScreenId::kMainMenu:
            return makeMainMenuScreen();
        case ScreenId::kBrowser:
            return makeBrowserScreen();
        case ScreenId::kSettings:
            return makeSettingsScreen(arg);
        case ScreenId::kControls:
            return makeControlsScreen(arg);
        case ScreenId::kCredits:
            return makeCreditsScreen();
        case ScreenId::kInGame:
            return makeInGameScreen();
        case ScreenId::kSaveState:
            return makeSlotScreen(true);
        case ScreenId::kLoadState:
            return makeSlotScreen(false);
    }
    return makeMainMenuScreen();
}

// Converts analog stick deflection into pseudo button bits so menus can use the stick.
uint32_t stickBits(const InputState &input) {
    uint32_t bits = 0;
    if (input.stickY > kStickThreshold) bits |= kButtonUp;
    if (input.stickY < -kStickThreshold) bits |= kButtonDown;
    if (input.stickX > kStickThreshold) bits |= kButtonRight;
    if (input.stickX < -kStickThreshold) bits |= kButtonLeft;
    return bits;
}

uint32_t lowestBit(uint32_t mask) { return mask & (~mask + 1u); }

}  // namespace

// A modal dialog: title, message and up to two buttons, or a raw button capture.
struct App::DialogView {
    std::string title;
    std::string message;
    bool capture = false;
    std::vector<std::unique_ptr<ActionRow>> buttons;
    int focus = 0;
    int result = -1;        // 0 confirm, 1 cancel, set by a button.
    uint32_t captured = 0;  // Button bit captured in capture mode.
    std::function<void()> onConfirm;
    std::function<void(uint32_t)> onCapture;
    float age = 0.0f;
};

App::App(UiHost &host, SettingsStore &settings, RomSource &roms) : host_(host), settings_(settings), roms_(roms) {
    palette_ = paletteFor(accent_);
}

App::~App() { shutdown(); }

bool App::init(int pixelWidth, int pixelHeight) {
    if (ready_) return true;
    if (!gl_.init(kFontAtlasWidth, kFontAtlasHeight)) {
        OSReport("[rmgui] App::init: renderer init failed\n");
        return false;
    }
    // Expand the alpha-only atlas to RGBA: white with coverage in alpha. The shader multiplies by the tint.
    std::vector<uint8_t> rgba(static_cast<std::size_t>(kFontAtlasWidth) * kFontAtlasHeight * 4);
    for (std::size_t i = 0; i < static_cast<std::size_t>(kFontAtlasWidth) * kFontAtlasHeight; ++i) {
        rgba[i * 4 + 0] = 255;
        rgba[i * 4 + 1] = 255;
        rgba[i * 4 + 2] = 255;
        rgba[i * 4 + 3] = kFontAtlasAlpha[i];
    }
    gl_.uploadAtlas(0, 0, kFontAtlasWidth, kFontAtlasHeight, rgba.data());
    reloadSettings();
    setFramebufferSize(pixelWidth, pixelHeight);
    ready_ = true;
    return true;
}

void App::shutdown() {
    if (!ready_) return;
    stack_.clear();
    dialog_.reset();
    gl_.shutdown();
    ready_ = false;
}

void App::setOverlay(bool overlay) {
    overlay_ = overlay;
}

void App::setFramebufferSize(int pixelWidth, int pixelHeight) {
    pixelWidth_ = std::max(1, pixelWidth);
    pixelHeight_ = std::max(1, pixelHeight);
}

void App::setRenderTarget(GLuint framebuffer) { gl_.setRenderTarget(framebuffer); }

void App::setRendererTrace(bool enabled) { gl_.setTrace(enabled); }

void App::setRendererPerSubmitAttribs(bool enabled) { gl_.setPerSubmitAttribs(enabled); }

void App::reloadSettings() {
    const int accent = std::clamp(settings_.getInt(settings_keys::kMenuAccent, 0), 0,
                                  static_cast<int>(AccentTheme::kCount) - 1);
    accent_ = static_cast<AccentTheme>(accent);
    palette_ = paletteFor(accent_);
    reducedMotion_ = settings_.getBool(settings_keys::kMenuReducedMotion, false);
}

MotionTokens App::motion() const {
    if (reducedMotion_) return MotionTokens{0.0f, 0.0f, 0.0f};
    return MotionTokens{};
}

void App::setAccent(AccentTheme accent) {
    accent_ = accent;
    palette_ = paletteFor(accent_);
    settings_.setInt(settings_keys::kMenuAccent, static_cast<int>(accent));
}

void App::setRomRoot(const std::string &root) {
    romRoot_ = root;
    romDir_ = root;
}

bool App::slotUsed(int slot) const {
    return slot >= 0 && slot < kSaveSlotCount && slots_[static_cast<std::size_t>(slot)];
}

void App::markSlot(int slot, bool used) {
    if (slot >= 0 && slot < kSaveSlotCount) slots_[static_cast<std::size_t>(slot)] = used;
}

// ---- Navigation (deferred to the start of the next frame) ----

void App::open(ScreenId id, int arg) {
    deferred_.push_back([this, id, arg]() {
        stack_.push_back(makeScreenFor(id, arg));
        stack_.back()->bind(*this);
        stack_.back()->build(*this);
    });
}

void App::replaceWith(ScreenId id, int arg) {
    deferred_.push_back([this, id, arg]() {
        if (!stack_.empty()) stack_.pop_back();
        stack_.push_back(makeScreenFor(id, arg));
        stack_.back()->bind(*this);
        stack_.back()->build(*this);
    });
}

void App::setRoot(ScreenId id, int arg) {
    deferred_.push_back([this, id, arg]() {
        stack_.clear();
        dialog_.reset();
        overlay_ = false;
        stack_.push_back(makeScreenFor(id, arg));
        stack_.back()->bind(*this);
        stack_.back()->build(*this);
    });
}

void App::back() {
    deferred_.push_back([this]() {
        if (stack_.size() > 1) stack_.pop_back();
    });
}

void App::openInGameMenu() {
    deferred_.push_back([this]() {
        stack_.clear();
        overlay_ = true;
        inGame_ = true;
        stack_.push_back(makeScreenFor(ScreenId::kInGame, 0));
        stack_.back()->bind(*this);
        stack_.back()->build(*this);
    });
}

void App::resumeGame() {
    deferred_.push_back([this]() {
        stack_.clear();
    });
}

void App::returnToMainMenu() {
    deferred_.push_back([this]() {
        stack_.clear();
        overlay_ = false;
        inGame_ = false;
        stack_.push_back(makeScreenFor(ScreenId::kMainMenu, 0));
        stack_.back()->bind(*this);
        stack_.back()->build(*this);
    });
}

void App::applyDeferred() {
    while (!deferred_.empty()) {
        std::vector<std::function<void()>> ops;
        ops.swap(deferred_);
        for (auto &op : ops) op();
    }
}

// ---- Dialogs and notifications ----

namespace {
// Splits message into at most maxLines lines that fit maxWidth. Words that do not fit go to the next line; the
// last allowed line is truncated with "..." through TextRenderer::fit().
std::vector<std::string> wrapLines(const TextRenderer &text, FontFaceId face, const std::string &message,
                                   float maxWidth, std::size_t maxLines) {
    std::vector<std::string> lines;
    std::string current;
    std::istringstream words(message);
    std::string word;
    while (words >> word) {
        const std::string candidate = current.empty() ? word : current + " " + word;
        if (current.empty() || text.width(face, candidate) <= maxWidth) {
            current = candidate;
        } else {
            lines.push_back(current);
            current = word;
        }
    }
    if (!current.empty()) lines.push_back(current);
    if (lines.size() > maxLines) {
        // Merge the overflow into the last allowed line before truncating it.
        std::string rest;
        for (std::size_t i = maxLines - 1; i < lines.size(); ++i) rest += (rest.empty() ? "" : " ") + lines[i];
        lines.resize(maxLines);
        lines.back() = rest;
    }
    for (std::string &line : lines) line = text.fit(face, line, maxWidth);
    return lines;
}

constexpr float kDialogX = 340.0f;
constexpr float kDialogY = 210.0f;
constexpr float kDialogW = 600.0f;
constexpr float kDialogH = 300.0f;
constexpr float kDialogButtonW = 250.0f;
constexpr float kDialogButtonH = 60.0f;
}  // namespace

void App::showConfirm(const std::string &title, const std::string &message, const std::string &confirmLabel,
                      std::function<void()> onConfirm) {
    dialog_ = std::make_unique<DialogView>();
    dialog_->title = title;
    dialog_->message = message;
    dialog_->onConfirm = std::move(onConfirm);
    DialogView *view = dialog_.get();
    auto confirm = std::make_unique<ActionRow>(confirmLabel, palette_.n64Red, [view]() { view->result = 0; });
    auto cancel = std::make_unique<ActionRow>("Cancel", palette_.n64Blue, [view]() { view->result = 1; });
    confirm->bounds = {kDialogX + 40.0f, kDialogY + kDialogH - 90.0f, kDialogButtonW, kDialogButtonH};
    cancel->bounds = {kDialogX + kDialogW - 40.0f - kDialogButtonW, kDialogY + kDialogH - 90.0f, kDialogButtonW,
                      kDialogButtonH};
    dialog_->buttons.push_back(std::move(confirm));
    dialog_->buttons.push_back(std::move(cancel));
    playSound(UiSound::kSelect);
}

void App::showCapture(const std::string &title, const std::string &message,
                      std::function<void(uint32_t bit)> onCapture) {
    dialog_ = std::make_unique<DialogView>();
    dialog_->title = title;
    dialog_->message = message;
    dialog_->capture = true;
    dialog_->onCapture = std::move(onCapture);
    DialogView *view = dialog_.get();
    auto cancel = std::make_unique<ActionRow>("Cancel", palette_.n64Blue, [view]() { view->result = 1; });
    cancel->bounds = {kDialogX + (kDialogW - kDialogButtonW) * 0.5f, kDialogY + kDialogH - 90.0f, kDialogButtonW,
                      kDialogButtonH};
    dialog_->buttons.push_back(std::move(cancel));
}

void App::showToast(const std::string &text) {
    toasts_.push_back(Toast{text, 0.0f, 2.5f});
    if (toasts_.size() > kMaxToasts) toasts_.erase(toasts_.begin());
    playSound(UiSound::kToast);
}

void App::playSound(UiSound sound) {
    if (settings_.getBool(settings_keys::kMenuSound, true)) host_.onUiSound(sound);
}

void App::finishDialog() {
    if (!dialog_) return;
    const bool done = dialog_->capture ? dialog_->captured != 0 || dialog_->result == 1 : dialog_->result >= 0;
    if (!done) return;
    std::unique_ptr<DialogView> view = std::move(dialog_);
    if (view->capture) {
        if (view->captured != 0 && view->onCapture) view->onCapture(view->captured);
    } else if (view->result == 0 && view->onConfirm) {
        view->onConfirm();
    }
}

// ---- Input ----

void App::updateRepeat(uint32_t held, uint32_t pressed, float dt, uint32_t *emit) {
    for (int b = 0; b < kButtonCount; ++b) {
        const uint32_t bit = 1u << b;
        if ((kRepeatMask & bit) == 0) continue;
        float &timer = repeatTimer_[static_cast<std::size_t>(b)];
        if (pressed & bit) {
            timer = kRepeatDelay;
        } else if (held & bit) {
            timer -= dt;
            if (timer <= 0.0f) {
                *emit |= bit;
                timer += kRepeatInterval;
            }
        } else {
            timer = 0.0f;
        }
    }
}

void App::routeTouch(float x, float y) {
    if (dialog_) {
        DialogView &d = *dialog_;
        if (d.capture) return;
        for (std::size_t i = 0; i < d.buttons.size(); ++i) {
            ActionRow &row = *d.buttons[i];
            if (row.contains(x, y)) {
                d.focus = static_cast<int>(i);
                row.activate();
                return;
            }
        }
        return;
    }
    if (!stack_.empty()) stack_.back()->onTouch(*this, x, y);
}

void App::updateDialog(float dt) {
    if (!dialog_) return;
    dialog_->age += dt;
    const float duration = motion().fast;
    for (std::size_t i = 0; i < dialog_->buttons.size(); ++i) {
        dialog_->buttons[i]->updateFocus(dt, static_cast<int>(i) == dialog_->focus, duration);
    }
}

// ---- Frame ----

void App::frame(const InputState &input, float dt) {
    if (!ready_) return;
    time_ += dt;
    applyDeferred();

    // Build the held mask (buttons plus stick deflection) and derive presses and repeats.
    const uint32_t held = input.buttons | stickBits(input);
    const uint32_t pressed = held & ~prevButtons_;
    uint32_t emit = pressed;
    updateRepeat(held, pressed, dt, &emit);
    prevButtons_ = held;
    const bool touchPressed = input.touchDown && !prevTouch_;
    prevTouch_ = input.touchDown;

    if (dialog_) {
        if (emit & kButtonB) {
            dialog_->result = 1;
        } else if (dialog_->capture) {
            const uint32_t bits = pressed & ~kButtonB;
            if (bits != 0) dialog_->captured = lowestBit(bits);
        } else {
            if (emit & (kButtonLeft | kButtonUp)) dialog_->focus = std::max(0, dialog_->focus - 1);
            if (emit & (kButtonRight | kButtonDown)) {
                dialog_->focus = std::min(static_cast<int>(dialog_->buttons.size()) - 1, dialog_->focus + 1);
            }
            if (emit & kButtonA) dialog_->buttons[static_cast<std::size_t>(dialog_->focus)]->activate();
        }
        if (touchPressed) routeTouch(input.touchX, input.touchY);
    } else {
        if (emit != 0 && !stack_.empty()) stack_.back()->onButton(*this, emit);
        if (touchPressed) routeTouch(input.touchX, input.touchY);
    }
    finishDialog();

    if (!stack_.empty()) stack_.back()->update(*this, dt);
    updateDialog(dt);
    for (Toast &t : toasts_) t.age += dt;
    toasts_.erase(std::remove_if(toasts_.begin(), toasts_.end(),
                                 [](const Toast &t) { return t.age >= t.life; }),
                  toasts_.end());

    // Nothing to show over the game: skip the GL work entirely so the emulator keeps the framebuffer.
    const bool hudOnly = overlay_ && stack_.empty() && !dialog_;
    if (hudOnly && toasts_.empty()) return;
    draw(dt);
}

void App::draw(float dt) {
    (void)dt;
    gl_.beginFrame(static_cast<int>(kCanvasWidth), static_cast<int>(kCanvasHeight), pixelWidth_, pixelHeight_);
    DrawContext ctx{gl_, text_, palette_, time_, 1.0f, reducedMotion_};
    if (overlay_) {
        const bool menuOpen = !stack_.empty() || dialog_;
        if (menuOpen) {
            // The backdrop is the last emulated frame, supplied by the host. Without one, a solid dim background.
            const unsigned int gameFrame = host_.gameFrameTexture();
            if (gameFrame != 0) {
                gl_.drawFramebufferCopy(gameFrame);
                fillRect(gl_, Rect{0.0f, 0.0f, kCanvasWidth, kCanvasHeight}, palette_.scrim);
            } else {
                fillRect(gl_, Rect{0.0f, 0.0f, kCanvasWidth, kCanvasHeight}, palette_.background);
            }
        }
    } else {
        const Color bg = palette_.background;
        glClearColor(bg.r, bg.g, bg.b, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
    }
    if (!stack_.empty()) stack_.back()->draw(ctx);
    drawDialog(ctx);
    drawToasts(ctx);
    gl_.endFrame();
}

void App::drawDialog(const DrawContext &ctx) const {
    if (!dialog_) return;
    const DialogView &d = *dialog_;
    const Palette &p = palette_;
    const Rect panel{kDialogX, kDialogY, kDialogW, kDialogH};
    fillRect(ctx.gl, Rect{0.0f, 0.0f, kCanvasWidth, kCanvasHeight}, withAlpha(p.scrim, ctx.alpha));
    fillChamferRect(ctx.gl, panel, 16.0f, withAlpha(p.surfaceRaised, ctx.alpha));
    const Color strip[4] = {p.n64Red, p.n64Blue, p.n64Green, p.n64Yellow};
    for (int i = 0; i < 4; ++i) {
        fillRect(ctx.gl, {panel.x + 150.0f * static_cast<float>(i), panel.y, 150.0f, 6.0f},
                 withAlpha(strip[i], ctx.alpha));
    }
    ctx.text.draw(kFaceTitle, panel.x + panel.w * 0.5f, panel.y + 32.0f, d.title, withAlpha(p.text, ctx.alpha),
                  TextAlign::kCenter);
    // Two message lines fit above the buttons (they start at panel.y + kDialogH - 90).
    const float lineH = ctx.text.lineHeight(kFaceBody);
    const std::vector<std::string> lines = wrapLines(ctx.text, kFaceBody, d.message, panel.w - 80.0f, 2);
    for (std::size_t i = 0; i < lines.size(); ++i) {
        ctx.text.draw(kFaceBody, panel.x + panel.w * 0.5f, panel.y + 116.0f + static_cast<float>(i) * lineH,
                      lines[i], withAlpha(p.textMuted, ctx.alpha), TextAlign::kCenter);
    }
    for (std::size_t i = 0; i < d.buttons.size(); ++i) {
        d.buttons[i]->draw(ctx, static_cast<int>(i) == d.focus);
    }
}

void App::drawToasts(const DrawContext &ctx) const {
    const Palette &p = palette_;
    float y = kCanvasHeight - 110.0f;
    for (auto it = toasts_.rbegin(); it != toasts_.rend(); ++it) {
        const float fadeDuration = motionDuration(0.25f);
        const float fadeIn = fadeDuration > 0.0f ? std::min(1.0f, it->age / fadeDuration) : 1.0f;
        const float fadeOut = std::min(1.0f, (it->life - it->age) / 0.4f);
        const float a = std::max(0.0f, std::min(fadeIn, fadeOut)) * ctx.alpha;
        const float slide = reducedMotion_ ? 0.0f : (1.0f - fadeIn) * 12.0f;
        const float textW = ctx.text.width(kFaceBody, it->text);
        const float pillW = textW + 64.0f;
        const Rect pill{kCanvasWidth * 0.5f - pillW * 0.5f, y + slide, pillW, 48.0f};
        fillChamferRect(ctx.gl, pill, 10.0f, withAlpha(p.surfaceRaised, 0.96f * a));
        fillRect(ctx.gl, {pill.x, pill.y, 6.0f, pill.h}, withAlpha(p.accent, a));
        ctx.text.draw(kFaceBody, kCanvasWidth * 0.5f, pill.y + 10.0f, it->text, withAlpha(p.text, a),
                      TextAlign::kCenter);
        y -= 60.0f;
    }
}

}  // namespace rmg_ui
