// Implementation of the widget library.
#include "rmg_ui/widgets.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <utility>

#include "rmg_ui/shapes.hpp"

namespace rmg_ui {
namespace {

constexpr float kRowPadX = 28.0f;
constexpr float kFocusGrow = 4.0f;
constexpr float kFocusThickness = 3.0f;

Color mix(const Color &a, const Color &b, float t) {
    const float k = std::clamp(t, 0.0f, 1.0f);
    return Color{a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k, a.a + (b.a - a.a) * k};
}

float textTop(const DrawContext &ctx, FontFaceId face, const Rect &r) {
    return r.y + (r.h - ctx.text.lineHeight(face)) * 0.5f;
}

// Draws the focus ring around r, fading in with focusT.
void drawFocusRing(const DrawContext &ctx, const Rect &r, float focusT) {
    if (focusT <= 0.001f) return;
    const Rect ring{r.x - kFocusGrow, r.y - kFocusGrow, r.w + 2.0f * kFocusGrow, r.h + 2.0f * kFocusGrow};
    strokeRect(ctx.gl, ring, kFocusThickness, withAlpha(ctx.palette.focus, focusT * ctx.alpha));
}

}  // namespace

Color tintForName(const std::string &name) {
    // FNV-1a hash picks one of the four N64 colors, so a file keeps its stripe across runs.
    std::uint32_t h = 2166136261u;
    for (unsigned char c : name) {
        h ^= c;
        h *= 16777619u;
    }
    switch (h % 4u) {
        case 0u:
            return Color{220.0f / 255.0f, 38.0f / 255.0f, 38.0f / 255.0f, 1.0f};
        case 1u:
            return Color{37.0f / 255.0f, 99.0f / 255.0f, 235.0f / 255.0f, 1.0f};
        case 2u:
            return Color{34.0f / 255.0f, 197.0f / 255.0f, 94.0f / 255.0f, 1.0f};
        default:
            return Color{250.0f / 255.0f, 204.0f / 255.0f, 21.0f / 255.0f, 1.0f};
    }
}

void Widget::updateFocus(float dt, bool focused, float duration) {
    const float target = focused ? 1.0f : 0.0f;
    if (duration <= 0.0f) {
        focusT_ = target;
        return;
    }
    const float step = dt / duration;
    if (focusT_ < target) focusT_ = std::min(target, focusT_ + step);
    if (focusT_ > target) focusT_ = std::max(target, focusT_ - step);
}

Color Widget::roleColor(const Palette &p, TextRole role) const {
    switch (role) {
        case TextRole::kMuted:
            return p.textMuted;
        case TextRole::kAccent:
            return p.accent;
        case TextRole::kDanger:
            return p.danger;
        case TextRole::kPrimary:
            break;
    }
    return p.text;
}

// ---- LabelWidget ----

LabelWidget::LabelWidget(std::string text, FontFaceId face, TextRole role, TextAlign align)
    : text_(std::move(text)), face_(face), role_(role), align_(align) {}

void LabelWidget::draw(const DrawContext &ctx, bool focused) const {
    (void)focused;
    float x = bounds.x;
    if (align_ == TextAlign::kCenter) x = bounds.x + bounds.w * 0.5f;
    if (align_ == TextAlign::kRight) x = bounds.x + bounds.w;
    const std::string shown = ctx.text.fit(face_, text_, bounds.w);
    ctx.text.draw(face_, x, bounds.y, shown, withAlpha(roleColor(ctx.palette, role_), ctx.alpha), align_);
}

// ---- PanelWidget ----

PanelWidget::PanelWidget(const Color &fill, bool chamfered, bool facetStrip)
    : fill_(fill), chamfered_(chamfered), facetStrip_(facetStrip) {}

void PanelWidget::draw(const DrawContext &ctx, bool focused) const {
    (void)focused;
    const Color fill = withAlpha(fill_, ctx.alpha);
    if (chamfered_) {
        fillChamferRect(ctx.gl, bounds, 14.0f, fill);
    } else {
        fillRect(ctx.gl, bounds, fill);
    }
    if (facetStrip_) {
        const Color colors[4] = {ctx.palette.n64Red, ctx.palette.n64Blue, ctx.palette.n64Green, ctx.palette.n64Yellow};
        const float seg = bounds.w / 4.0f;
        for (int i = 0; i < 4; ++i) {
            fillRect(ctx.gl, {bounds.x + seg * i, bounds.y, seg, 6.0f}, withAlpha(colors[i], ctx.alpha));
        }
    }
}

// ---- ActionRow ----

ActionRow::ActionRow(std::string label, Color stripe, std::function<void()> onPress)
    : label_(std::move(label)), stripe_(stripe), onPress_(std::move(onPress)) {
    focusable = true;
}

void ActionRow::draw(const DrawContext &ctx, bool focused) const {
    const Palette &p = ctx.palette;
    const float t = focusT_;
    const Color bg = mix(highlight_ ? p.surfaceRaised : p.surface, p.surfaceRaised, t);
    const float a = ctx.alpha * (enabled ? 1.0f : 0.45f);
    fillRect(ctx.gl, bounds, withAlpha(bg, a));
    if (t > 0.001f) fillRect(ctx.gl, {bounds.x, bounds.y, bounds.w * t, bounds.h}, withAlpha(p.accent, 0.18f * t * a));
    fillRect(ctx.gl, {bounds.x, bounds.y, 8.0f, bounds.h}, withAlpha(stripe_, a));
    ctx.text.draw(kFaceLabel, bounds.x + kRowPadX, textTop(ctx, kFaceLabel, bounds), label_,
                  withAlpha(p.text, a), TextAlign::kLeft);
    if (!rightText_.empty()) {
        ctx.text.draw(kFaceBody, bounds.x + bounds.w - kRowPadX, textTop(ctx, kFaceBody, bounds), rightText_,
                      withAlpha(p.textMuted, a), TextAlign::kRight);
    }
    drawFocusRing(ctx, bounds, focused ? std::max(t, 0.0f) : 0.0f);
}

bool ActionRow::activate() {
    if (!enabled || !onPress_) return false;
    onPress_();
    return true;
}

// ---- OptionRow ----

OptionRow::OptionRow(std::string label, std::vector<std::string> options, int index,
                     std::function<void(int)> onChange)
    : label_(std::move(label)), options_(std::move(options)), index_(0), onChange_(std::move(onChange)) {
    focusable = true;
    index_ = options_.empty() ? 0 : std::clamp(index, 0, static_cast<int>(options_.size()) - 1);
}

void OptionRow::setIndex(int index) {
    if (options_.empty()) return;
    const int clamped = std::clamp(index, 0, static_cast<int>(options_.size()) - 1);
    if (clamped == index_) return;
    index_ = clamped;
    if (onChange_) onChange_(index_);
}

void OptionRow::draw(const DrawContext &ctx, bool focused) const {
    const Palette &p = ctx.palette;
    const float t = focusT_;
    fillRect(ctx.gl, bounds, withAlpha(mix(p.surface, p.surfaceRaised, t), ctx.alpha));
    ctx.text.draw(kFaceLabel, bounds.x + kRowPadX, textTop(ctx, kFaceLabel, bounds), label_,
                  withAlpha(p.text, ctx.alpha));
    const std::string value = options_.empty() ? std::string() : options_[static_cast<std::size_t>(index_)];
    const std::string shown = focused ? "< " + value + " >" : value;
    ctx.text.draw(kFaceLabel, bounds.x + bounds.w - kRowPadX, textTop(ctx, kFaceLabel, bounds), shown,
                  withAlpha(p.accentValue, ctx.alpha), TextAlign::kRight);
    drawFocusRing(ctx, bounds, focused ? t : 0.0f);
}

bool OptionRow::activate() {
    if (options_.empty()) return false;
    setIndex((index_ + 1) % static_cast<int>(options_.size()));
    return true;
}

bool OptionRow::navigate(int dx, int dy) {
    (void)dy;
    if (dx == 0 || options_.empty()) return false;
    setIndex(index_ + dx);
    return true;
}

// ---- SliderRow ----

namespace {
constexpr float kTrackWidth = 240.0f;
constexpr float kTrackRight = 120.0f;  // Distance from the row's right edge to the track's right end.
}  // namespace

SliderRow::SliderRow(std::string label, int min, int max, int step, int value, std::string suffix,
                     std::function<void(int)> onChange)
    : label_(std::move(label)),
      min_(min),
      max_(max),
      step_(std::max(1, step)),
      value_(std::clamp(value, min, max)),
      suffix_(std::move(suffix)),
      onChange_(std::move(onChange)) {
    focusable = true;
}

void SliderRow::setValue(int value) {
    const int clamped = std::clamp(value, min_, max_);
    if (clamped == value_) return;
    value_ = clamped;
    if (onChange_) onChange_(value_);
}

void SliderRow::draw(const DrawContext &ctx, bool focused) const {
    const Palette &p = ctx.palette;
    const float t = focusT_;
    fillRect(ctx.gl, bounds, withAlpha(mix(p.surface, p.surfaceRaised, t), ctx.alpha));
    ctx.text.draw(kFaceLabel, bounds.x + kRowPadX, textTop(ctx, kFaceLabel, bounds), label_,
                  withAlpha(p.text, ctx.alpha));
    const float trackX = bounds.x + bounds.w - kTrackRight - kTrackWidth;
    const float trackY = bounds.y + bounds.h * 0.5f - 5.0f;
    const float frac = max_ > min_ ? static_cast<float>(value_ - min_) / static_cast<float>(max_ - min_) : 0.0f;
    fillRect(ctx.gl, {trackX, trackY, kTrackWidth, 10.0f}, withAlpha(p.outline, ctx.alpha));
    fillRect(ctx.gl, {trackX, trackY, kTrackWidth * frac, 10.0f}, withAlpha(p.accent, ctx.alpha));
    fillCircle(ctx.gl, trackX + kTrackWidth * frac, trackY + 5.0f, 11.0f, withAlpha(p.focus, ctx.alpha), 16);
    const std::string value = std::to_string(value_) + suffix_;
    ctx.text.draw(kFaceBody, bounds.x + bounds.w - kRowPadX, textTop(ctx, kFaceBody, bounds), value,
                  withAlpha(p.text, ctx.alpha), TextAlign::kRight);
    drawFocusRing(ctx, bounds, focused ? t : 0.0f);
}

bool SliderRow::navigate(int dx, int dy) {
    (void)dy;
    if (dx == 0) return false;
    setValue(value_ + dx * step_);
    return true;
}

bool SliderRow::tap(float x, float y) {
    (void)y;
    const float trackX = bounds.x + bounds.w - kTrackRight - kTrackWidth;
    const float frac = std::clamp((x - trackX) / kTrackWidth, 0.0f, 1.0f);
    const int steps = (max_ - min_) / step_;
    const int nearest = static_cast<int>(std::lround(frac * static_cast<float>(steps)));
    setValue(min_ + nearest * step_);
    return true;
}

// ---- TabBar ----

TabBar::TabBar(std::vector<std::string> labels, int current, std::function<void(int)> onChange)
    : labels_(std::move(labels)), current_(0), onChange_(std::move(onChange)) {
    focusable = true;
    current_ = labels_.empty() ? 0 : std::clamp(current, 0, static_cast<int>(labels_.size()) - 1);
}

void TabBar::setCurrent(int index) {
    if (labels_.empty()) return;
    const int clamped = std::clamp(index, 0, static_cast<int>(labels_.size()) - 1);
    if (clamped == current_) return;
    current_ = clamped;
    if (onChange_) onChange_(current_);
}

void TabBar::draw(const DrawContext &ctx, bool focused) const {
    const Palette &p = ctx.palette;
    if (labels_.empty()) return;
    const float tabW = bounds.w / static_cast<float>(labels_.size());
    fillRect(ctx.gl, {bounds.x, bounds.y + bounds.h - 2.0f, bounds.w, 2.0f}, withAlpha(p.outline, ctx.alpha));
    for (std::size_t i = 0; i < labels_.size(); ++i) {
        const float x = bounds.x + tabW * static_cast<float>(i);
        const bool active = static_cast<int>(i) == current_;
        const Color c = active ? p.text : p.textMuted;
        ctx.text.draw(kFaceLabel, x + tabW * 0.5f, textTop(ctx, kFaceLabel, bounds), labels_[i],
                      withAlpha(c, ctx.alpha), TextAlign::kCenter);
        if (active) fillRect(ctx.gl, {x + 16.0f, bounds.y + bounds.h - 6.0f, tabW - 32.0f, 6.0f}, withAlpha(p.accent, ctx.alpha));
    }
    drawFocusRing(ctx, bounds, focused ? focusT_ : 0.0f);
}

bool TabBar::navigate(int dx, int dy) {
    (void)dy;
    if (dx == 0) return false;
    setCurrent(current_ + dx);
    return true;
}

bool TabBar::tap(float x, float y) {
    (void)y;
    if (labels_.empty()) return false;
    const float tabW = bounds.w / static_cast<float>(labels_.size());
    setCurrent(static_cast<int>((x - bounds.x) / tabW));
    return true;
}

// ---- ListWidget ----

ListWidget::ListWidget(float rowHeight, int visibleRows) : rowHeight_(rowHeight), visibleRows_(visibleRows) {
    focusable = true;
}

void ListWidget::setItems(std::vector<ListItem> items) {
    items_ = std::move(items);
    selected_ = 0;
    scroll_ = 0;
    if (onSelect_ && !items_.empty()) onSelect_(0);
}

void ListWidget::select(int index) {
    if (items_.empty()) return;
    const int last = static_cast<int>(items_.size()) - 1;
    const int next = std::clamp(index, 0, last);
    if (next == selected_) return;
    selected_ = next;
    if (selected_ < scroll_) scroll_ = selected_;
    if (selected_ >= scroll_ + visibleRows_) scroll_ = selected_ - visibleRows_ + 1;
    if (onSelect_) onSelect_(selected_);
}

bool ListWidget::activate() {
    if (items_.empty() || !onActivate_) return false;
    onActivate_(selected_);
    return true;
}

bool ListWidget::tap(float x, float y) {
    (void)x;
    if (items_.empty()) return false;
    const int row = static_cast<int>((y - bounds.y) / rowHeight_);
    if (row < 0 || row >= visibleRows_) return false;
    const int index = scroll_ + row;
    if (index >= static_cast<int>(items_.size())) return false;
    select(index);
    return activate();
}

bool ListWidget::navigate(int dx, int dy) {
    if (dy != 0) {
        select(selected_ + dy);
        return true;
    }
    return false;
}

bool ListWidget::pageBy(int dir) {
    if (items_.empty()) return false;
    select(selected_ + dir * visibleRows_);
    return true;
}

void ListWidget::draw(const DrawContext &ctx, bool focused) const {
    const Palette &p = ctx.palette;
    const float rowW = bounds.w - 18.0f;
    if (items_.empty()) {
        ctx.text.draw(kFaceBody, bounds.x + bounds.w * 0.5f, bounds.y + 24.0f, "Nothing to show here",
                      withAlpha(p.textMuted, ctx.alpha), TextAlign::kCenter);
        return;
    }
    ctx.gl.setClip(bounds);
    for (int r = 0; r < visibleRows_; ++r) {
        const int index = scroll_ + r;
        if (index >= static_cast<int>(items_.size())) break;
        const ListItem &item = items_[static_cast<std::size_t>(index)];
        const Rect row{bounds.x, bounds.y + rowHeight_ * static_cast<float>(r), rowW, rowHeight_ - 6.0f};
        const bool sel = index == selected_;
        fillRect(ctx.gl, row, withAlpha(sel && focused ? p.surfaceRaised : p.surface, ctx.alpha));
        const Color stripe = item.isDirectory ? p.n64Yellow : item.tint;
        fillRect(ctx.gl, {row.x, row.y, 8.0f, row.h}, withAlpha(stripe, ctx.alpha));
        const float textY = row.y + (row.h - ctx.text.lineHeight(kFaceBody)) * 0.5f;
        const float labelMax = row.w - 2.0f * kRowPadX - 160.0f;
        const std::string label = ctx.text.fit(kFaceBody, item.isDirectory ? item.label + "/" : item.label, labelMax);
        ctx.text.draw(kFaceBody, row.x + kRowPadX, textY, label, withAlpha(p.text, ctx.alpha));
        if (!item.detail.empty()) {
            ctx.text.draw(kFaceBody, row.x + row.w - kRowPadX, textY, item.detail,
                          withAlpha(p.textMuted, ctx.alpha), TextAlign::kRight);
        }
        if (sel && focused) strokeRect(ctx.gl, {row.x - 2.0f, row.y - 2.0f, row.w + 4.0f, row.h + 4.0f}, 3.0f,
                                       withAlpha(p.focus, ctx.alpha));
    }
    ctx.gl.setClip(Rect{});
    // Scroll bar.
    const float track = bounds.h;
    const float total = static_cast<float>(items_.size());
    const float thumbH = std::max(24.0f, track * static_cast<float>(visibleRows_) / total);
    const float maxScroll = std::max(1.0f, total - static_cast<float>(visibleRows_));
    const float thumbY = bounds.y + (track - thumbH) * (static_cast<float>(scroll_) / maxScroll);
    fillRect(ctx.gl, {bounds.x + bounds.w - 6.0f, bounds.y, 6.0f, track}, withAlpha(p.outline, ctx.alpha));
    fillRect(ctx.gl, {bounds.x + bounds.w - 6.0f, thumbY, 6.0f, thumbH}, withAlpha(p.accent, ctx.alpha));
}

// ---- ThumbnailWidget ----

ThumbnailWidget::ThumbnailWidget(std::string title, bool filled) : title_(std::move(title)), filled_(filled) {}

void ThumbnailWidget::draw(const DrawContext &ctx, bool focused) const {
    (void)focused;
    const Palette &p = ctx.palette;
    const Color base = Color{0.12f, 0.13f, 0.16f, 1.0f};
    fillChamferRect(ctx.gl, bounds, 12.0f, withAlpha(base, ctx.alpha));
    if (!filled_) {
        // Empty slot: outline only, with a hint.
        strokeRect(ctx.gl, bounds, 2.0f, withAlpha(p.outline, ctx.alpha));
        ctx.text.draw(kFaceBody, bounds.x + bounds.w * 0.5f, bounds.y + bounds.h * 0.5f - 14.0f, "No image",
                      withAlpha(p.textMuted, ctx.alpha), TextAlign::kCenter);
        return;
    }
    const Color tint = tintForName(title_);
    const float cx = bounds.x + bounds.w * 0.5f;
    const float cy = bounds.y + bounds.h * 0.5f;
    const float r = std::min(bounds.w, bounds.h) * 0.42f;
    // Three faceted triangles around the center, in the N64 palette.
    const Color facets[3] = {tint, p.n64Blue, p.n64Yellow};
    for (int i = 0; i < 3; ++i) {
        const float a0 = -1.5708f + 2.0944f * static_cast<float>(i);
        const float a1 = a0 + 2.0944f;
        ctx.gl.drawTriangle(cx, cy, cx + r * std::cos(a0), cy + r * std::sin(a0), cx + r * std::cos(a1),
                            cy + r * std::sin(a1), withAlpha(facets[i], 0.55f * ctx.alpha));
    }
    const std::string letter = title_.empty() ? "?" : std::string(1, static_cast<char>(std::toupper(static_cast<unsigned char>(title_[0]))));
    ctx.text.draw(kFaceTitle, cx, cy - 16.0f, letter, withAlpha(p.text, ctx.alpha), TextAlign::kCenter);
}

}  // namespace rmg_ui
