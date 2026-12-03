// Implementation of the Screen base class: focus, input defaults, and shared chrome.
#include "rmg_ui/screen.hpp"

#include <algorithm>

#include "rmg_ui/app.hpp"
#include "rmg_ui/shapes.hpp"

namespace rmg_ui {

void Screen::update(App &app, float dt) {
    enterT_ += dt;
    const float focusDuration = app.motion().fast;
    for (std::size_t i = 0; i < widgets_.size(); ++i) {
        widgets_[i]->updateFocus(dt, static_cast<int>(i) == focus_, focusDuration);
        widgets_[i]->update(dt);
    }
    onUpdate(app, dt);
}

void Screen::draw(const DrawContext &ctx) const {
    const float fadeDuration = app_ != nullptr ? app_->motion().base : 0.0f;
    const float fade = fadeDuration > 0.0f ? std::min(1.0f, enterT_ / fadeDuration) : 1.0f;
    DrawContext local = ctx;
    local.alpha = ctx.alpha * fade;
    if (!transparentBackground()) drawBackdrop(local);
    drawExtras(local);
    for (std::size_t i = 0; i < widgets_.size(); ++i) {
        if (!widgets_[i]->bounds.w) continue;
        widgets_[i]->draw(local, static_cast<int>(i) == focus_);
    }
}

bool Screen::onButton(App &app, uint32_t pressed) {
    Widget *focused = (focus_ >= 0 && focus_ < static_cast<int>(widgets_.size())) ? widgets_[focus_].get() : nullptr;
    if (pressed & kButtonA) {
        if (focused != nullptr && focused->activate()) {
            app.playSound(UiSound::kSelect);
            return true;
        }
        return false;
    }
    if (pressed & kButtonB) return onBack(app);
    if (pressed & (kButtonUp | kButtonDown)) {
        const int dy = (pressed & kButtonUp) ? -1 : 1;
        if (focused != nullptr && focused->navigate(0, dy)) {
            app.playSound(UiSound::kMove);
            return true;
        }
        moveFocus(dy);
        return true;
    }
    if (pressed & (kButtonLeft | kButtonRight)) {
        const int dx = (pressed & kButtonLeft) ? -1 : 1;
        if (focused != nullptr && focused->navigate(dx, 0)) {
            app.playSound(UiSound::kMove);
            return true;
        }
        return false;
    }
    if (pressed & (kButtonL | kButtonR)) {
        const int dir = (pressed & kButtonL) ? -1 : 1;
        if (focused != nullptr && focused->pageBy(dir)) return true;
        return onPage(app, dir);
    }
    if (pressed & (kButtonX | kButtonY | kButtonStart | kButtonSelect)) {
        const uint32_t bit = pressed & (kButtonX | kButtonY | kButtonStart | kButtonSelect);
        return onShortcut(app, bit);
    }
    return false;
}

bool Screen::onTouch(App &app, float x, float y) {
    (void)app;
    for (std::size_t i = 0; i < widgets_.size(); ++i) {
        Widget *w = widgets_[i].get();
        if (!w->focusable || !w->contains(x, y)) continue;
        setFocus(static_cast<int>(i));
        return w->tap(x, y);
    }
    return false;
}

bool Screen::onBack(App &app) {
    app.back();
    return true;
}

Widget *Screen::add(std::unique_ptr<Widget> widget) {
    Widget *raw = widget.get();
    widgets_.push_back(std::move(widget));
    if (focus_ < 0 && raw->focusable) focus_ = static_cast<int>(widgets_.size()) - 1;
    return raw;
}

void Screen::clearWidgets() {
    widgets_.clear();
    focus_ = -1;
}

void Screen::setFocus(int index) {
    if (index < 0 || index >= static_cast<int>(widgets_.size())) return;
    if (!widgets_[static_cast<std::size_t>(index)]->focusable) return;
    focus_ = index;
}

void Screen::moveFocus(int dir) {
    if (focus_ < 0) {
        focusFirst();
        return;
    }
    int i = focus_ + dir;
    while (i >= 0 && i < static_cast<int>(widgets_.size())) {
        const Widget &w = *widgets_[static_cast<std::size_t>(i)];
        if (w.focusable && w.enabled) {
            focus_ = i;
            return;
        }
        i += dir;
    }
}

void Screen::focusFirst() {
    focus_ = -1;
    for (std::size_t i = 0; i < widgets_.size(); ++i) {
        if (widgets_[i]->focusable && widgets_[i]->enabled) {
            focus_ = static_cast<int>(i);
            return;
        }
    }
}

void Screen::drawChrome(const DrawContext &ctx, const std::string &title, const std::string &subtitle,
                        const std::string &hint) const {
    const Palette &p = ctx.palette;
    ctx.text.draw(kFaceTitle, kSafeX, kSafeY, title, withAlpha(p.text, ctx.alpha));
    const Color strip[4] = {p.n64Red, p.n64Blue, p.n64Green, p.n64Yellow};
    for (int i = 0; i < 4; ++i) {
        fillRect(ctx.gl, {kSafeX + 40.0f * static_cast<float>(i), kSafeY + 46.0f, 36.0f, 5.0f},
                 withAlpha(strip[i], ctx.alpha));
    }
    if (!subtitle.empty()) {
        ctx.text.draw(kFaceBody, kSafeX, kSafeY + 62.0f, subtitle, withAlpha(p.textMuted, ctx.alpha));
    }
    const float footerY = kCanvasHeight - kSafeY - 30.0f;
    fillRect(ctx.gl, {kSafeX, footerY - 12.0f, kCanvasWidth - 2.0f * kSafeX, 1.0f}, withAlpha(p.outline, ctx.alpha));
    ctx.text.draw(kFaceBody, kSafeX, footerY, hint, withAlpha(p.textMuted, ctx.alpha));
}

}  // namespace rmg_ui
