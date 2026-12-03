// Retained widget library: labels, panels, rows, lists, tabs and sliders.
#ifndef RMG_UI_WIDGETS_HPP
#define RMG_UI_WIDGETS_HPP

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "rmg_ui/geometry.hpp"
#include "rmg_ui/gl_renderer.hpp"
#include "rmg_ui/rom_list.hpp"
#include "rmg_ui/text.hpp"
#include "rmg_ui/theme.hpp"

namespace rmg_ui {

// Everything a widget needs to draw one frame.
struct DrawContext {
    GlRenderer &gl;
    const TextRenderer &text;
    const Palette &palette;
    float time = 0.0f;       // Seconds since the app started, for ambient animation.
    float alpha = 1.0f;      // Global fade multiplier for screen and dialog transitions.
    bool reducedMotion = false;
};

// Semantic text colors.
enum class TextRole {
    kPrimary,
    kMuted,
    kAccent,
    kDanger,
};

// Base class. Widgets are positioned by the screen (bounds are canvas units).
class Widget {
  public:
    virtual ~Widget() = default;

    Rect bounds;
    bool focusable = false;
    bool enabled = true;

    // Advances focus animation. duration is the transition length in seconds (0 when reduced motion).
    void updateFocus(float dt, bool focused, float duration);
    virtual void update(float dt) { (void)dt; }

    virtual void draw(const DrawContext &ctx, bool focused) const = 0;

    // A button press or tap on a focused widget. Returns true if the press was consumed.
    virtual bool activate() { return false; }
    // Touch at (x, y) inside bounds. Defaults to activate().
    virtual bool tap(float x, float y) {
        (void)x;
        (void)y;
        return activate();
    }
    // Directional input. Returns true if the widget consumed it (otherwise focus moves).
    virtual bool navigate(int dx, int dy) {
        (void)dx;
        (void)dy;
        return false;
    }
    // Left and right trigger page changes on the owning screen.
    virtual bool pageBy(int dir) {
        (void)dir;
        return false;
    }

    bool contains(float x, float y) const { return enabled && bounds.contains(x, y); }

  protected:
    float focusT_ = 0.0f;  // 0 when unfocused, 1 when focused, animated.
    Color roleColor(const Palette &p, TextRole role) const;
};

// Static text.
class LabelWidget final : public Widget {
  public:
    LabelWidget(std::string text, FontFaceId face, TextRole role, TextAlign align = TextAlign::kLeft);
    void setText(const std::string &text) { text_ = text; }
    void draw(const DrawContext &ctx, bool focused) const override;

  private:
    std::string text_;
    FontFaceId face_;
    TextRole role_;
    TextAlign align_;
};

// Decorative panel. facetStrip draws the four N64 colors along the top edge.
class PanelWidget final : public Widget {
  public:
    PanelWidget(const Color &fill, bool chamfered, bool facetStrip = false);
    void setFill(const Color &fill) { fill_ = fill; }
    void draw(const DrawContext &ctx, bool focused) const override;

  private:
    Color fill_;
    bool chamfered_;
    bool facetStrip_;
};

// Row that runs a callback when activated. Used for menu entries and dialog buttons.
class ActionRow final : public Widget {
  public:
    ActionRow(std::string label, Color stripe, std::function<void()> onPress);
    void setRightText(const std::string &text) { rightText_ = text; }
    void setLabel(const std::string &label) { label_ = label; }
    void setHighlight(bool on) { highlight_ = on; }
    void draw(const DrawContext &ctx, bool focused) const override;
    bool activate() override;

  private:
    std::string label_;
    std::string rightText_;
    Color stripe_;
    std::function<void()> onPress_;
    bool highlight_ = false;
};

// Enumeration row: Left and Right (or A) change the value. onChange receives the new index.
class OptionRow final : public Widget {
  public:
    OptionRow(std::string label, std::vector<std::string> options, int index, std::function<void(int)> onChange);
    int index() const { return index_; }
    void draw(const DrawContext &ctx, bool focused) const override;
    bool activate() override;
    bool navigate(int dx, int dy) override;

  private:
    void setIndex(int index);
    std::string label_;
    std::vector<std::string> options_;
    int index_;
    std::function<void(int)> onChange_;
};

// Integer slider row. Left and Right change the value by step.
class SliderRow final : public Widget {
  public:
    SliderRow(std::string label, int min, int max, int step, int value, std::string suffix,
              std::function<void(int)> onChange);
    int value() const { return value_; }
    void draw(const DrawContext &ctx, bool focused) const override;
    bool navigate(int dx, int dy) override;
    bool tap(float x, float y) override;

  private:
    void setValue(int value);
    std::string label_;
    int min_;
    int max_;
    int step_;
    int value_;
    std::string suffix_;
    std::function<void(int)> onChange_;
};

// Horizontal tab strip. Left and Right change the tab; L and R page the owner too.
class TabBar final : public Widget {
  public:
    TabBar(std::vector<std::string> labels, int current, std::function<void(int)> onChange);
    int current() const { return current_; }
    void setCurrent(int index);
    void draw(const DrawContext &ctx, bool focused) const override;
    bool navigate(int dx, int dy) override;
    bool tap(float x, float y) override;

  private:
    std::vector<std::string> labels_;
    int current_;
    std::function<void(int)> onChange_;
};

// Item in a ListWidget.
struct ListItem {
    std::string label;
    std::string detail;  // Right-aligned text, for example a size.
    bool isDirectory = false;
    Color tint;          // Stripe color for files, derived from the name.
};

// Scrolling list with a selection and a scroll bar. Up and Down move the selection,
// L and R page through it, A (or a tap) activates the selected item.
class ListWidget final : public Widget {
  public:
    ListWidget(float rowHeight, int visibleRows);
    void setItems(std::vector<ListItem> items);
    int selected() const { return selected_; }
    bool empty() const { return items_.empty(); }
    const std::vector<ListItem> &items() const { return items_; }
    void setOnActivate(std::function<void(int)> cb) { onActivate_ = std::move(cb); }
    void setOnSelect(std::function<void(int)> cb) { onSelect_ = std::move(cb); }

    void draw(const DrawContext &ctx, bool focused) const override;
    bool activate() override;
    bool tap(float x, float y) override;
    bool navigate(int dx, int dy) override;
    bool pageBy(int dir) override;

  private:
    void select(int index);
    float rowHeight_;
    int visibleRows_;
    int selected_ = 0;
    int scroll_ = 0;
    std::vector<ListItem> items_;
    std::function<void(int)> onActivate_;
    std::function<void(int)> onSelect_;
};

// Procedural cover art: faceted shape in a color derived from the title, with the first letter.
class ThumbnailWidget final : public Widget {
  public:
    ThumbnailWidget(std::string title, bool filled);
    void setTitle(const std::string &title) { title_ = title; }
    void setFilled(bool filled) { filled_ = filled; }
    void draw(const DrawContext &ctx, bool focused) const override;

  private:
    std::string title_;
    bool filled_;
};

// Derives a stable N64-palette tint from a name (used for file stripes and thumbnails).
Color tintForName(const std::string &name);

}  // namespace rmg_ui

#endif  // RMG_UI_WIDGETS_HPP
