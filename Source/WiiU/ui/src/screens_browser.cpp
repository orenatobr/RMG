// Game browser: scrolling ROM list, folder navigation, cover placeholder and details.
#include <cstdio>

#include "rmg_ui/app.hpp"
#include "rmg_ui/rom_list.hpp"
#include "rmg_ui/shapes.hpp"

namespace rmg_ui {
namespace {

constexpr int kVisibleRows = 8;
constexpr float kRowHeight = 56.0f;

std::string sizeText(uint64_t bytes) {
    if (bytes == 0) return std::string();
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
    return std::string(buf);
}

class BrowserScreen final : public Screen {
  public:
    BrowserScreen() : Screen(ScreenId::kBrowser) {}

    void build(App &app) override {
        clearWidgets();
        auto list = std::make_unique<ListWidget>(kRowHeight, kVisibleRows);
        list_ = list.get();
        list->bounds = {kSafeX, 170.0f, 780.0f, kRowHeight * kVisibleRows};
        list->setOnActivate([this](int index) { activateItem(index); });
        list->setOnSelect([this](int index) { selectItem(index); });
        add(std::move(list));

        auto panel = std::make_unique<PanelWidget>(app.palette().surface, true);
        panel->bounds = {880.0f, 170.0f, 336.0f, kRowHeight * kVisibleRows};
        add(std::move(panel));

        auto thumb = std::make_unique<ThumbnailWidget>("", false);
        thumb_ = thumb.get();
        thumb->bounds = {904.0f, 194.0f, 288.0f, 180.0f};
        add(std::move(thumb));

        auto name = std::make_unique<LabelWidget>("", kFaceLabel, TextRole::kPrimary);
        name_ = name.get();
        name->bounds = {904.0f, 392.0f, 288.0f, 37.0f};
        add(std::move(name));

        auto detail = std::make_unique<LabelWidget>("", kFaceBody, TextRole::kMuted);
        detail_ = detail.get();
        detail->bounds = {904.0f, 436.0f, 288.0f, 29.0f};
        add(std::move(detail));

        auto count = std::make_unique<LabelWidget>("", kFaceBody, TextRole::kMuted, TextAlign::kRight);
        count_ = count.get();
        count->bounds = {kCanvasWidth - kSafeX - 480.0f, kSafeY + 14.0f, 480.0f, 29.0f};
        add(std::move(count));

        refresh(app);
    }

    void onUpdate(App &app, float dt) override {
        (void)dt;
        if (pendingRefresh_) {
            pendingRefresh_ = false;
            refresh(app);
        }
    }

    void drawExtras(const DrawContext &ctx) const override {
        drawChrome(ctx, "Choose Game", subtitle(), "Up/Down Move   A Open or Play   B Up folder   L/R Page   X Refresh");
    }

    bool onButton(App &app, uint32_t pressed) override {
        if ((pressed & kButtonX) != 0) {
            refresh(app);
            return true;
        }
        if ((pressed & kButtonB) != 0 && app.romDir() != app.romRoot()) {
            app.setRomDir(parentPath(app.romDir(), app.romRoot()));
            refresh(app);
            return true;
        }
        return Screen::onButton(app, pressed);
    }

  private:
    std::string subtitle() const {
        const std::string &root = app().romRoot();
        const std::string &dir = app().romDir();
        if (dir == root) return "Games folder: " + root;
        return "Folder: " + dir.substr(root.size());
    }

    void refresh(App &app) {
        entries_ = buildRomListing(app.romDir(), app.roms().list(app.romDir()));
        std::vector<ListItem> items;
        items.reserve(entries_.size());
        for (const RomEntry &e : entries_) {
            ListItem item;
            item.label = e.label;
            item.detail = e.isDirectory ? std::string() : sizeText(e.sizeBytes);
            item.isDirectory = e.isDirectory;
            item.tint = tintForName(e.label);
            items.push_back(item);
        }
        const std::size_t n = entries_.size();
        count_->setText(std::to_string(n) + (n == 1 ? " item" : " items"));
        list_->setItems(std::move(items));
        if (entries_.empty()) {
            name_->setText("");
            detail_->setText("");
            thumb_->setFilled(false);
        }
    }

    void selectItem(int index) {
        if (index < 0 || index >= static_cast<int>(entries_.size())) return;
        const RomEntry &e = entries_[static_cast<std::size_t>(index)];
        name_->setText(e.label);
        detail_->setText(e.isDirectory ? std::string("Folder") : "ROM file, " + sizeText(e.sizeBytes));
        thumb_->setTitle(e.label);
        thumb_->setFilled(!e.isDirectory);
    }

    // Runs inside the list's activate(), so it only changes the list contents, never destroys widgets.
    void activateItem(int index) {
        if (index < 0 || index >= static_cast<int>(entries_.size())) return;
        const RomEntry e = entries_[static_cast<std::size_t>(index)];
        App &a = app();
        if (e.isDirectory) {
            a.setRomDir(e.path);
            pendingRefresh_ = true;
            return;
        }
        a.playSound(UiSound::kSelect);
        a.showToast("Starting " + e.label);
        a.host().onLaunchRom(e.path);
    }

    ListWidget *list_ = nullptr;
    ThumbnailWidget *thumb_ = nullptr;
    LabelWidget *name_ = nullptr;
    LabelWidget *detail_ = nullptr;
    LabelWidget *count_ = nullptr;
    std::vector<RomEntry> entries_;
    bool pendingRefresh_ = false;
};

}  // namespace

std::unique_ptr<Screen> makeBrowserScreen() { return std::make_unique<BrowserScreen>(); }

}  // namespace rmg_ui
