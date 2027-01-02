// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "views/colors.h"
#include "views/folderwindow.h"
#include "views/browseroptions.h"
#include "core/thumbnails.h"
#include "base/thread_pool.h"
#include <sys/statvfs.h>
#include <chrono>
#include "core/preferences.h"
#include "core/standardfolders.h"
#include "model/places.h"
#include "ops/operations.h"
#include "views/folderview.h"
#include "views/gridview.h"
#include "dialogs/archivepasswordprompt.h"
#include "views/foldermenu.h"
#include "views/pathbar.h"
#include "views/sidebar.h"
#include "views/style.h"
#include "views/viewmodebuttons.h"

#include "base/event_loop.h"
#include "base/i18n.h"
#include "ui/about_dialog.h"
#include "ui/application.h"
#include "ui/color_provider.h"
#include "ui/progress_bar.h"
#include "ui/dialog_window.h"
#include "ui/header_button.h"
#include "ui/header_button_group.h"
#include "ui/keys.h"
#include "ui/label.h"
#include "ui/menu.h"
#include "ui/navigation_buttons.h"
#include "ui/painter.h"
#include "ui/shortcut_convention.h"
#include "ui/sidebar_divider.h"
#include "ui/cell_layout.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/drag.h"
#include "ui/window.h"
#include "ui/window_controls.h"
#include "ui/window_header.h"
#include "ui/window_tab_bar.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <functional>
#include <set>

namespace fm {

using ui::rounding::centeredStart;
using cutefish::i18n::format;
using cutefish::i18n::tr;
using cutefish::i18n::trn;

static constexpr double kSmallSpacing = 6;
static constexpr double kLargeSpacing = 12;
static constexpr double kButtonSize = 32;
static constexpr double kHeaderEndMargin = 19.0 / 3;
static constexpr double kButtonsTopMargin = 4;
// From the sidebar's edge to the back and forward plate.
static constexpr double kNavigationStart = 10;
static constexpr double kBarHeight = 34;
static constexpr double kMinimumWidth = 600;
static constexpr double kMinimumContentWidth = kMinimumWidth - SideBar::kDefaultWidth;
// A disk image's window when its image keeps no arrangement.
static constexpr ui::SizeF kDiskImageContentSize {640, 400};
static constexpr ui::SizeF kMinimumDiskImageSize {320, 200};
static constexpr double kNewTabButtonSize = 28;
// From the track's end and from the window's edge to the button.
static constexpr double kNewTabStartGap = 2;
static constexpr double kNewTabEndMargin = 10;
static constexpr const char* kTabMimeType = "application/x-cutefish-filemanager-tab";

// Where a search looks, home or the folder it started from.
class SearchScopeBar : public ui::View
{
public:
    SearchScopeBar()
    {
        setName("searchScopeBar");
        m_label = addChild<ui::Label>(tr("Search:"));
        m_home = addChild<ui::Label>(tr("Home"));
        m_folder = addChild<ui::Label>();
        m_folder->setElide(ui::Label::Elide::Middle);
        m_busy = addChild<ui::BusyIndicator>();
    }

    void retranslate()
    {
        m_label->setText(tr("Search:"));
        m_home->setText(tr("Home"));
        requestLayout();
    }

    void setModel(FolderModel* model, const std::string& folderName)
    {
        m_model = model;
        // TRANSLATORS: the folder a search looks in, in quotation marks.
        m_folder->setText(format(tr("“{name}”"), {{"name", folderName}}));
        requestLayout();
        requestPaint();
    }

    bool acceptsPointer() const override { return true; }

protected:
    bool folderIsHome() const
    {
        return m_model && m_model->resolvedUrl() == FolderModel::resolve("~");
    }

    void layout() override
    {
        const ui::Theme& theme = ui::Theme::current();
        const double height = geometry().height;
        const double scopeHeight = 24;
        double x = kSmallSpacing * 1.5 + kSmallSpacing;
        m_label->setColor(theme.disabledText);
        const ui::SizeF label = m_label->sizeHint();
        m_label->setGeometry({x, centeredStart(height, label.height), std::ceil(label.width), label.height});
        x += std::ceil(label.width) + kSmallSpacing;

        const bool home = folderIsHome() || (m_model && m_model->searchHome());
        const bool folder = m_model && !m_model->searchHome();
        m_homeRect = place(m_home, x, home);
        x = m_homeRect.x + m_homeRect.width + kSmallSpacing;
        m_folder->setVisible(!folderIsHome());
        if (m_folder->isVisible())
            m_folderRect = place(m_folder, x, folder, 240);
        else
            m_folderRect = {};

        m_busy->setVisible(m_model && m_model->searchBusy());
        m_busy->setGeometry({geometry().width - kLargeSpacing - 16, centeredStart(height, 16), 16, 16});
        (void)scopeHeight;
    }

    ui::RectF place(ui::Label* label, double x, bool selected, double maximum = 0)
    {
        const ui::Theme& theme = ui::Theme::current();
        const double height = geometry().height;
        const ui::SizeF hint = label->sizeHint();
        double width = std::ceil(hint.width + kLargeSpacing * 2);
        if (maximum > 0)
            width = std::min(width, maximum);
        label->setColor(selected ? theme.highlight : theme.text);
        const double textWidth = std::min(hint.width, width - kLargeSpacing * 2);
        const ui::RectF rect {x, centeredStart(height, 24), width, 24};
        label->setGeometry({rect.x + centeredStart(width, textWidth), rect.y + centeredStart(24, hint.height),
                            textWidth, hint.height});
        return rect;
    }

    void paint(ui::Painter& painter) override
    {
        const auto plate = [&](const ui::RectF& rect, bool selected, int index) {
            ui::Color fill {0, 0, 0, 0};
            if (selected)
                fill = ui::color(FmColor::SearchScopeSelected);
            else if (m_pressed == index)
                fill = style::textAlpha(0.1);
            else if (m_hovered == index)
                fill = style::textAlpha(0.05);
            if (fill.a)
                painter.drawSmoothRectangle(rect, rect.height / 2, fill);
        };
        plate(m_homeRect, folderIsHome() || (m_model && m_model->searchHome()), 0);
        if (m_folder->isVisible())
            plate(m_folderRect, m_model && !m_model->searchHome(), 1);
    }

    int scopeAt(ui::PointF point) const
    {
        if (m_homeRect.contains(point))
            return 0;
        if (m_folder->isVisible() && m_folderRect.contains(point))
            return 1;
        return -1;
    }

    void hoverMove(const ui::PointerEvent& event) override
    {
        const int hovered = scopeAt(event.position);
        if (hovered != m_hovered) {
            m_hovered = hovered;
            requestPaint();
        }
    }
    void pointerMove(const ui::PointerEvent& event) override { hoverMove(event); }
    void pointerLeave() override
    {
        m_hovered = -1;
        requestPaint();
    }
    void pointerPress(const ui::PointerEvent& event) override
    {
        m_pressed = scopeAt(event.position);
        requestPaint();
    }
    void pointerRelease(const ui::PointerEvent& event) override
    {
        const int pressed = m_pressed;
        m_pressed = -1;
        requestPaint();
        if (pressed < 0 || pressed != scopeAt(event.position) || !m_model)
            return;
        m_model->setSearchHome(pressed == 0);
        requestLayout();
    }

private:
    FolderModel* m_model = nullptr;
    ui::Label* m_label;
    ui::Label* m_home;
    ui::Label* m_folder;
    ui::BusyIndicator* m_busy;
    ui::RectF m_homeRect;
    ui::RectF m_folderRect;
    int m_hovered = -1;
    int m_pressed = -1;
};

// "Trash" and its Empty button.
class TrashBar : public ui::View
{
public:
    TrashBar()
    {
        setName("trashBar");
        m_title = addChild<ui::Label>(tr("Trash"));
        m_title->setWeight(600);
        // TRANSLATORS: a button that empties the Trash.
        m_empty = addChild<ui::DialogButton>(tr("Empty"));
        m_empty->setName("emptyTrashButton");
        for (const auto& child : m_empty->children()) {
            if (auto* label = dynamic_cast<ui::Label*>(child.get()))
                label->setFontSize(0);
        }
        m_empty->onClicked = [this] {
            if (m_model)
                m_model->emptyTrash();
        };
    }

    void retranslate()
    {
        m_title->setText(tr("Trash"));
        m_empty->setText(tr("Empty"));
        requestLayout();
    }

    void setModel(FolderModel* model)
    {
        m_model = model;
        requestLayout();
    }

    bool acceptsPointer() const override { return true; }

protected:
    void layout() override
    {
        const double height = geometry().height;
        const ui::SizeF title = m_title->sizeHint();
        m_title->setGeometry({kSmallSpacing * 1.5 + kSmallSpacing, centeredStart(height, title.height),
                              std::ceil(title.width), title.height});
        const ui::SizeF button = m_empty->sizeHint();
        const double width = std::ceil(button.width);
        m_empty->setGeometry({geometry().width - kLargeSpacing - width, centeredStart(height, 24), width, 24});
        m_empty->setEnabled(m_model && m_model->count() > 0);
    }

private:
    FolderModel* m_model = nullptr;
    ui::Label* m_title;
    ui::DialogButton* m_empty;
};

// The header's own part: back, forward, the path bar, view mode and search, from the
// sidebar's edge; in a disk image's window, the volume's name alone.
class HeaderRow : public ui::View
{
public:
    explicit HeaderRow(ui::WindowHeader* header)
        : m_header(header)
    {
        navigation = addChild<ui::NavigationButtons>();
        back = navigation->back();
        back->setName("backButton");
        forward = navigation->forward();
        forward->setName("forwardButton");
        pathBar = addChild<PathBar>();
        viewMode = addChild<ViewModeButtons>();
        searchPlate = addChild<ui::HeaderButtonGroup>();
        search = searchPlate->addButton("search");
        search->setName("searchButton");
        title = addChild<ui::Label>();
        title->setName("windowTitle");
        title->setWeight(700);
        title->setElide(ui::Label::Elide::Middle);
        title->setVisible(false);
        actions = addChild<ui::HeaderButtonGroup>();
        more = actions->addButton("menu");
        more->setToolTip(tr("Toolbar actions"));
        for (const auto& [name, flag] : std::vector<std::pair<std::string,int>>{
                {tr("New Folder"), Preferences::NewFolder}, {tr("Info"), Preferences::Info},
                {tr("Terminal"), Preferences::Terminal}, {tr("Preview"), Preferences::PreviewAction},
                {tr("Connect"), Preferences::Connect}}) {
            auto* button = addChild<ui::DialogButton>(name);
            button->onClicked = [this, flag] { if (onAction) onAction(flag); };
            button->setVisible(false);
            actionButtons.emplace_back(flag, button);
        }
        actions->setVisible(false);
    }

    void setTitleOnly(bool titleOnly)
    {
        m_titleOnly = titleOnly;
        navigation->setVisible(!titleOnly);
        pathBar->setVisible(!titleOnly);
        viewMode->setVisible(!titleOnly);
        searchPlate->setVisible(!titleOnly);
        title->setVisible(titleOnly);
        if (titleOnly) {
            actions->setVisible(false);
            for (const auto& [flag, button] : actionButtons) button->setVisible(false);
        }
        requestLayout();
    }

    ui::NavigationButtons* navigation;
    ui::HeaderButton* back;
    ui::HeaderButton* forward;
    PathBar* pathBar;
    ViewModeButtons* viewMode;
    ui::HeaderButtonGroup* searchPlate;
    ui::HeaderButton* search;
    ui::Label* title;
    ui::HeaderButtonGroup* actions;
    ui::HeaderButton* more;
    std::function<void(int)> onAction;
    std::vector<std::pair<int, ui::DialogButton*>> actionButtons;
    double sidebarWidth = SideBar::kDefaultWidth;

protected:
    void layout() override
    {
        if (m_titleOnly) {
            layoutTitle();
            return;
        }
        double x = std::max(sidebarWidth + kNavigationStart, m_header->leadingInset() + kSmallSpacing);
        const double right = geometry().width;
        // The plate is centred on the window controls' line.
        const ui::SizeF plate = navigation->sizeHint();
        navigation->setGeometry({x, kButtonsTopMargin + (kButtonSize - plate.height) / 2, plate.width,
                                 plate.height});
        x += plate.width + ui::window_controls::kSpacing;
        // The end margin lines the search glyph up with the tab bar's "+" below.
        const double end = right - kHeaderEndMargin;
        const ui::SizeF searchPlateSize = searchPlate->sizeHint();
        const double searchX = end - (kButtonSize + searchPlateSize.width) / 2;
        searchPlate->setGeometry({searchX, kButtonsTopMargin + (kButtonSize - searchPlateSize.height) / 2,
                                  searchPlateSize.width, searchPlateSize.height});
        const ui::SizeF viewModeSize = viewMode->sizeHint();
        const double viewModeX = searchX - ui::window_controls::kSpacing - viewModeSize.width;
        viewMode->setGeometry({viewModeX, kButtonsTopMargin + (kButtonSize - viewModeSize.height) / 2,
                               viewModeSize.width, viewModeSize.height});
        double pathEnd = viewModeX - ui::window_controls::kSpacing;
        const int flags = Preferences::instance().toolbarActions();
        double directWidth = 0;
        for (const auto& [flag, button] : actionButtons)
            if (flags & flag) directWidth += button->sizeHint().width + kSmallSpacing;
        const bool direct = flags && pathEnd - x >= directWidth + 120;
        actions->setVisible(flags && !direct);
        if (flags && !direct) {
            const auto hint = actions->sizeHint();
            pathEnd -= hint.width + kSmallSpacing;
            actions->setGeometry({pathEnd+kSmallSpacing, kButtonsTopMargin+(kButtonSize-hint.height)/2, hint.width,hint.height});
        }
        for (auto it=actionButtons.rbegin(); it!=actionButtons.rend(); ++it) {
            const bool shown = direct && (flags & it->first);
            it->second->setVisible(shown);
            if (!shown) continue;
            const double w = it->second->sizeHint().width;
            pathEnd -= w+kSmallSpacing;
            it->second->setGeometry({pathEnd+kSmallSpacing,kButtonsTopMargin+2,w,kButtonSize-4});
        }
        pathBar->setGeometry({x, kButtonsTopMargin, std::max(0.0, pathEnd - x), kButtonSize});
    }

private:
    // Centred on the window, clear of the controls by as much at the end as
    // they take at the start; the capitals centred on the controls' line.
    void layoutTitle()
    {
        const double width = geometry().width;
        const double height = geometry().height;
        const double scale = window() ? window()->scale() : 1;
        const double inset = m_header->leadingInset() + kSmallSpacing;
        const double available = std::max(0.0, width - 2 * inset);
        const ui::SizeF hint = title->sizeHint();
        const double textWidth = std::min(available, std::ceil(hint.width));
        title->setColor(ui::ColorId::Text);
        const double x = std::round(centeredStart(width, textWidth) * scale) / scale;
        const double y = std::round((height / 2 - title->capCenter()) * scale) / scale;
        title->setGeometry({x, y, textWidth, hint.height});
    }

    ui::WindowHeader* m_header;
    bool m_titleOnly = false;
};

// Optional browser footer, below the scrollable content. Use the same
// breadcrumb component as the navigation toolbar; the search-results path
// strip stays with the page and takes precedence during a search.
class FolderFooter : public ui::View
{
public:
    FolderFooter()
    {
        setName("folderFooter");
        setClipsChildren(true);
        path = addChild<Breadcrumbs>(true);
        path->setName("bottomPathBar");
        status = addChild<ui::Label>();
        status->setName("statusBar");
        status->setElide(ui::Label::Elide::Right);
        status->setTextAlignment(ui::Label::TextAlignment::Center);
        path->setVisible(false);
        status->setVisible(false);
        setVisible(false);
    }

    void update(const FolderModel& model, bool showPath, bool showStatus)
    {
        const bool searching = !model.searchText().empty();
        m_pathShown = showPath && !searching;
        m_statusShown = showStatus;
        path->setVisible(m_pathShown);
        status->setVisible(m_statusShown);
        setVisible(heightHint() > 0);
        if (m_pathShown) {
            // Don't rebuild crumbs on selection/count changes. No filesystem
            // IO or directory enumeration is performed by the footer.
            const std::string url = model.resolvedUrl().empty() ? model.url() : model.resolvedUrl();
            if (url != m_pathUrl) {
                m_pathUrl = url;
                path->setCrumbs(url.empty() ? std::vector<Crumb>() : pathCrumbs(url));
            }
        }
        if (m_statusShown) {
            const int count = std::max(0, model.count());
            const int selected = std::clamp(model.selectionCount(), 0, count);
            std::string text;
            if (searching && model.searchBusy())
                text = tr("Searching…");
            else if (model.status() == FolderModel::Status::Listing)
                text = tr("Loading…");
            else if (model.status() == FolderModel::Status::Canceled)
                text = tr("Folder unavailable");
            else if (model.status() == FolderModel::Status::None)
                text.clear();
            else if (selected > 0)
                text = format(tr("{selected} of {total} selected"),
                              {{"selected", std::to_string(selected)}, {"total", std::to_string(count)}});
            else if (searching)
                text = trn("{n} result", "{n} results", uint64_t(count));
            else
                text = trn("{n} item", "{n} items", uint64_t(count));
            m_statusText = text;
            updateCapacity(model);
            applyStatus();
        }
        if (!m_statusShown) {
            m_capacityJob = {};
            m_capacityPath.clear();
            m_capacity.clear();
        }
        requestLayout();
        requestPaint();
    }

    void invalidatePath() { m_pathUrl.clear(); }
    double heightHint() const { return (m_pathShown ? kPathHeight : 0) + (m_statusShown ? kStatusHeight : 0); }

    Breadcrumbs* path;
    ui::Label* status;

protected:
    void layout() override
    {
        const double width = geometry().width;
        path->setGeometry({3, 0, std::max(0.0, width - 9), m_pathShown ? kPathHeight : 0});
        const double top = m_pathShown ? kPathHeight : 0;
        status->setColor(ui::Theme::current().text);
        const double labelHeight = status->sizeHint().height;
        status->setGeometry({8, top + centeredStart(kStatusHeight, labelHeight),
                             std::max(0.0, width - 16), labelHeight});
    }

    void paint(ui::Painter& painter) override
    {
        painter.fillRect(localRect(), ui::Theme::current().secondBackground);
        const ui::Color line = ui::color(ui::ColorId::Separator);
        painter.fillRect({0, 0, geometry().width, 1}, line);
        if (m_pathShown && m_statusShown)
            painter.fillRect({0, kPathHeight, geometry().width, 1}, line);
    }

private:
    static constexpr double kPathHeight = 30;
    static constexpr double kStatusHeight = 25;
    bool m_pathShown = false;
    bool m_statusShown = false;
    std::string m_pathUrl;
    std::string m_statusText, m_capacityPath, m_capacity;
    base::Job m_capacityJob;
    std::chrono::steady_clock::time_point m_capacityTime;
    void applyStatus() {
        const std::string label = m_capacity.empty() ? m_statusText : m_statusText + "  •  " + m_capacity;
        if (status->text() != label) status->setText(label);
    }
    void updateCapacity(const FolderModel& model) {
        const std::string path = model.url();
        if (!Preferences::instance().showFreeSpace() || !model.searchText().empty() ||
            !path.starts_with('/') || thumbnails::isOnMount(path) ||
            path.starts_with("/proc") || path.starts_with("/sys") || path.starts_with("/dev")) {
            m_capacityJob = {};
            m_capacityPath.clear();
            m_capacity.clear();
            return;
        }
        const auto now = std::chrono::steady_clock::now();
        if (path == m_capacityPath && (m_capacityJob.isPending() || now - m_capacityTime < std::chrono::seconds(10)))
            return;
        if (path != m_capacityPath) m_capacity.clear();
        m_capacityPath=path;
        m_capacityTime=now;
        m_capacityJob=base::runInThread([path] {
            struct statvfs info {};
            if (::statvfs(path.c_str(), &info) != 0) return std::string();
            return formatSize(uint64_t(info.f_bavail)*uint64_t(info.f_frsize));
        }, [this,path](std::string size) {
            if (path!=m_capacityPath || !m_statusShown) return;
            m_capacity=size.empty()? std::string() : format(tr("{size} available"),{{"size",size}});
            applyStatus();
        });
    }
};

class FolderWindowRoot : public ui::View
{
public:
    FolderWindowRoot(FolderWindow* window, bool standalone)
        : standalone(standalone)
        , m_window(window)
    {
        sidebar = addChild<SideBar>(FolderWindow::kHeaderInset);
        pages = addChild<ui::View>();
        pages->setName("pages");
        footer = addChild<FolderFooter>();
        tabBar = addChild<ui::WindowTabBar>();
        tabBar->setName("folderTabBar");
        tabBar->setTabWidthRange(140, 0);
        tabBar->setTrackInsets({kSmallSpacing, 4, kNewTabStartGap + kNewTabButtonSize + kNewTabEndMargin, 4});
        tabBar->setPressedFeedback(true);
        newTab = addChild<ui::HeaderButton>("add", kNewTabButtonSize);
        newTab->setName("newTab");
        newTab->setPlateAlphas({0.05, 0.10}, {0.05, 0.10});
        scopeBar = addChild<SearchScopeBar>();
        trashBar = addChild<TrashBar>();
        header = addChild<ui::WindowHeader>(FolderWindow::kHeaderInset);
        row = header->setContent<HeaderRow>(header);
        header->setContentUnderButtons(true);
        row->setTitleOnly(standalone);
        divider = addChild<ui::SidebarDivider>(SideBar::kMinimumWidth, SideBar::kMaximumWidth,
                                               SideBar::kDefaultWidth);
        divider->setName("sidebarDivider");
        sidebar->setVisible(!standalone);
        divider->setVisible(!standalone);
        sidebarWidth = std::clamp(Preferences::instance().sidebarWidth(), SideBar::kMinimumWidth,
                                  SideBar::kMaximumWidth);
        divider->onResized = [this](double width) {
            sidebarWidth = width;
            requestLayout();
        };
        divider->onFinished = [this](double width) {
            sidebarWidth = width;
            requestLayout();
            Preferences::instance().setSidebarWidth(width);
        };
    }

    // A disk image's window: the pages and the header, no sidebar.
    const bool standalone;
    SideBar* sidebar;
    ui::SidebarDivider* divider;
    double sidebarWidth;
    ui::View* pages;
    FolderFooter* footer;
    ui::WindowTabBar* tabBar;
    ui::HeaderButton* newTab;
    SearchScopeBar* scopeBar;
    TrashBar* trashBar;
    ui::WindowHeader* header;
    HeaderRow* row;
    bool tabsShown = false;
    bool scopeShown = false;
    bool trashShown = false;

    double barsHeight() const
    {
        return FolderWindow::kHeaderInset + (tabsShown ? FolderWindow::kTabBarHeight : 0) + (scopeShown ? kBarHeight : 0)
                + (trashShown ? kBarHeight : 0);
    }

protected:
    void layout() override
    {
        const double width = geometry().width;
        const double height = geometry().height;
        // The folder view keeps the width it has at the window's minimum size.
        const double widest = std::max(SideBar::kMinimumWidth,
                                       std::min(SideBar::kMaximumWidth, width - kMinimumContentWidth));
        const bool showSidebar = !standalone && Preferences::instance().showSidebar();
        sidebar->setVisible(showSidebar);
        divider->setVisible(showSidebar);
        const double left = showSidebar ? std::min(sidebarWidth, widest) : 0;
        sidebar->setGeometry({0, 0, left, height});
        row->sidebarWidth = left;
        row->requestLayout();
        divider->setSidebarWidth(left);
        divider->setGeometry({left - ui::SidebarDivider::kWidth / 2, 0, ui::SidebarDivider::kWidth, height});
        const double footerHeight = standalone ? 0 : footer->heightHint();
        const ui::RectF content {left, 0, std::max(0.0, width - left), std::max(0.0, height - footerHeight)};
        footer->setGeometry({left, content.height, content.width, footerHeight});
        pages->setGeometry(content);
        for (const auto& page : pages->children())
            page->setGeometry({0, 0, content.width, content.height});

        double y = FolderWindow::kHeaderInset;
        const double tabBarHeight = tabsShown ? FolderWindow::kTabBarHeight : 0;
        tabBar->setVisible(tabsShown);
        tabBar->setGeometry({left, y, content.width, tabBarHeight});
        newTab->setVisible(tabsShown);
        newTab->setGeometry({left + content.width - kNewTabEndMargin - kNewTabButtonSize,
                             y + centeredStart(tabBarHeight, kNewTabButtonSize), kNewTabButtonSize,
                             kNewTabButtonSize});
        y += tabBarHeight;
        scopeBar->setVisible(scopeShown);
        scopeBar->setGeometry({left, y, content.width, scopeShown ? kBarHeight : 0});
        y += scopeShown ? kBarHeight : 0;
        trashBar->setVisible(trashShown);
        trashBar->setGeometry({left, y, content.width, trashShown ? kBarHeight : 0});

        header->setGeometry({0, 0, width, FolderWindow::kHeaderInset});
        m_window->updateBlur();
    }

    // Takes a tab pulled out of a window of this process over the header or
    // the tabs; while it is there the tab bar shows it where it would drop.
    bool canDrop(const ui::DropOffer& offer) const override
    {
        return !standalone && sourceOf(offer) != nullptr;
    }

    void dragEnter(const ui::DragEvent& event) override
    {
        dragUpdate(event);
    }

    uint32_t dragUpdate(const ui::DragEvent& event) override
    {
        const double bottom = FolderWindow::kHeaderInset + (tabsShown ? FolderWindow::kTabBarHeight : 0);
        const bool over = event.position.y < bottom;
        const double x = event.position.x - tabBar->geometry().x;
        if (over && !m_window->m_incoming) {
            FolderWindow* source = sourceOf(*event.offer);
            FolderPage* page = source ? source->currentPage() : nullptr;
            m_window->setIncoming(true);
            tabBar->beginIncoming(page ? page->tabTitle() : std::string(), x);
        } else if (over) {
            tabBar->setIncomingX(x);
        } else if (m_window->m_incoming) {
            dragLeave();
        }
        return over ? ui::MoveAction : ui::NoAction;
    }

    void dragLeave() override
    {
        if (!m_window->m_incoming)
            return;
        tabBar->endIncoming(false);
        m_window->setIncoming(false);
    }

    uint32_t drop(const ui::DragEvent& event) override
    {
        FolderWindow* source = sourceOf(*event.offer);
        if (!source || !m_window->m_incoming) {
            dragLeave();
            return ui::NoAction;
        }
        const int index = tabBar->incomingIndex();
        tabBar->endIncoming(true);
        m_window->m_incoming = false;
        m_window->adoptTab(source, index);
        return ui::MoveAction;
    }

private:
    FolderWindow* sourceOf(const ui::DropOffer& offer) const
    {
        const ui::DragSource* source = offer.localSource();
        if (!source || !offer.hasMimeType(kTabMimeType) || source->context == m_window)
            return nullptr;
        return static_cast<FolderWindow*>(const_cast<void*>(source->context));
    }

    FolderWindow* m_window;
};

FolderWindow::FolderWindow(FileManagerHost* host, const FolderPage::Start& start, ui::SizeF size, Kind kind)
    : m_host(host)
    , m_kind(kind)
    , m_window(std::make_unique<ui::Window>())
{
    m_window->setTitle(tr("Files"));
    if (m_kind == Kind::DiskImage) {
        // At the size the image was made for when it says, never smaller,
        // so no stored place falls outside.
        const ui::SizeF content = start.arrangement ? start.arrangement->contentSize() : ui::SizeF {};
        if (content.width > 0 && content.height > 0) {
            m_fitted = true;
            m_window->setMinimumSize(fittedSize(content));
            m_window->resize(fittedSize(content));
        } else {
            m_window->setMinimumSize(kMinimumDiskImageSize);
            m_window->resize(fittedSize(kDiskImageContentSize));
        }
    } else {
        m_window->setMinimumSize({kMinimumWidth, 500});
        if (size.width > 0 && size.height > 0) {
            m_window->resize(size);
        } else {
            m_window->resize({828, 500});
            m_window->setRestoresSize("main");
        }
    }

    auto root = std::make_unique<FolderWindowRoot>(this, m_kind == Kind::DiskImage);
    m_root = root.get();
    m_window->setContentView(std::move(root));
    // The platform's zoom fits such a window to its content, which it is already.
    if (m_fitted)
        m_root->header->setMaximizeEnabled(false);
    m_sidebar = m_root->sidebar;
    m_sidebar->setTitle(tr("Files"));
    m_pathBar = m_root->row->pathBar;
    m_tabBar = m_root->tabBar;
    m_back = m_root->row->back;
    m_forward = m_root->row->forward;
    m_root->row->viewMode->onModeSelected = [this](int mode) { chooseView(mode); };
    m_root->row->onAction = [this](int flag) { runToolbarAction(flag); };
    m_root->row->more->onClicked = [this] { showToolbarActions(); };
    m_toast = std::make_unique<ui::Toast>(m_window.get());

    m_back->onClicked = [this] {
        if (FolderPage* page = currentPage())
            page->goBack();
    };
    m_forward->onClicked = [this] {
        if (FolderPage* page = currentPage())
            page->goForward();
    };
    m_root->row->search->onClicked = [this] { m_pathBar->openSearch(); };

    m_pathBar->onItemClicked = [this](const std::string& path) {
        if (FolderPage* page = currentPage())
            page->openUrl(path);
    };
    m_pathBar->onEditorAccepted = [this](const std::string& path) {
        if (FolderPage* page = currentPage())
            page->openUrl(path);
    };
    m_pathBar->onOpenInNewTab = [this](const std::string& path) { openTab(path); };
    m_pathBar->onOpenInNewWindow = [this](const std::string& path) {
        if (FolderPage* page = currentPage())
            page->model().openInNewWindow(path);
    };
    m_pathBar->onFinished = [this] {
        if (FolderPage* page = currentPage())
            page->focusView();
    };
    m_root->footer->path->onItemClicked = m_pathBar->onItemClicked;
    m_root->footer->path->onOpenInNewTab = m_pathBar->onOpenInNewTab;
    m_root->footer->path->onOpenInNewWindow = m_pathBar->onOpenInNewWindow;

    m_sidebar->onClicked = [this](const std::string& path) {
        if (FolderPage* page = currentPage())
            page->openUrl(path);
    };
    m_sidebar->onOpenInNewTab = [this](const std::string& path) { openTab(path); };
    m_sidebar->onOpenInNewWindow = [this](const std::string& path) {
        if (FolderPage* page = currentPage())
            page->model().openInNewWindow(path);
    };

    m_root->newTab->onClicked = [this] {
        if (FolderPage* page = currentPage())
            openTab(page->currentUrl());
    };
    m_tabBar->onCurrentChanged = [this](int index) { setCurrentTab(index); };
    m_tabBar->onCloseRequested = [this](int index) { closeTab(index); };
    m_tabBar->onMoveRequested = [this](int from, int to) { moveTab(from, to); };
    m_tabBar->onContextMenuRequested = [this](int index, ui::PointF position) { showTabMenu(index, position); };
    m_tabBar->onDetachRequested = [this](int index, ui::PointF position) {
        // Later, not from inside the tab bar's own handler: taking the tab out
        // changes the tabs it is running over.
        base::EventLoop::current()->post([this, alive = m_alive, index, position] {
            if (*alive)
                detachTab(index, position);
        });
    };

    m_window->onActiveChanged = [this] {
        updateBackground();
        if (m_window->isActive()) {
            applyFittedSize();
            if (FolderPage* page = currentPage())
                page->activatePreview();
        }
    };
    m_window->onStatesChanged = [this] { updateBackground(); };
    m_window->onCloseRequested = [this] { close(); };
    m_subscriptions.push_back(Preferences::instance().changed.connect([this] { updateHeader(); }));
    m_subscriptions.push_back(ui::Application::instance()->languageChanged.connect([this] { retranslate(); }));

    m_subscriptions.push_back(OperationsClient::instance().trashEmptied.connect([this] {
        for (int i = tabCount() - 1; i >= 0; --i) {
            if (m_tabs[size_t(i)].page->model().isTrash())
                closeTab(i);
        }
    }));
    m_subscriptions.push_back(m_sidebar->places().changed.connect([this] { updateMounts(); }));
    updateMounts();

    addShortcuts();
    buildMainMenu();
    openTabSelecting(start);
    updateTitle();
    updateBackground();
}

FolderWindow::~FolderWindow()
{
    *m_alive = false;
}

FolderPage* FolderWindow::currentPage() const
{
    return m_tabs.empty() ? nullptr : m_tabs[size_t(std::clamp(m_currentTab, 0, int(m_tabs.size()) - 1))].page;
}

// Every tab keeps its folder, history, view, selection, scroll position and
// search, and an open rename or path editor its text.
void FolderWindow::retranslate()
{
    updateTitle();
    m_sidebar->setTitle(tr("Files"));
    m_sidebar->retranslate();
    m_pathBar->retranslate();
    m_root->footer->invalidatePath();
    m_root->row->viewMode->retranslate();
    m_root->scopeBar->retranslate();
    m_root->trashBar->retranslate();
    for (const Tab& tab : m_tabs)
        tab.page->retranslate();
    if (m_detachedTab)
        m_detachedTab->page->retranslate();
    if (FolderPage* page = currentPage())
        m_pathBar->updateUrl(page->currentUrl());
    if (m_archivePassword)
        m_archivePassword->retranslate();
    if (m_aboutDialog) {
        m_aboutDialog.reset();
        showAbout();
    }
    buildMainMenu();
    updateTabBar();
    updateHeader();
}

void FolderWindow::updateTitle()
{
    FolderPage* page = currentPage();
    if (m_kind != Kind::DiskImage || !page) {
        m_window->setTitle(tr("Files"));
        return;
    }
    const std::string name = page->folderName();
    m_window->setTitle(name);
    if (m_root->row->title->text() != name) {
        m_root->row->title->setText(name);
        m_root->row->requestLayout();
    }
}

void FolderWindow::show()
{
    m_window->show();
}

void FolderWindow::close()
{
    // The window goes on the next turn, not from inside its own handlers.
    m_closed = true;
    m_window->hide();
    base::EventLoop::current()->post([this, alive = m_alive] {
        if (*alive)
            m_host->windowClosed(this);
    });
}

void FolderWindow::addShortcuts()
{
    ui::Window& window = *m_window;
    window.addShortcut(ui::ControlModifier, 'w', [this] { closeTab(m_currentTab); });
    window.addShortcut(ui::ControlModifier, 'k', [this] { m_sidebar->connectToServer(); });
    // A disk image's window has no tabs and no search field.
    if (m_kind == Kind::DiskImage)
        return;
    window.addShortcut(ui::ControlModifier, 't', [this] {
        if (FolderPage* page = currentPage())
            openTab(page->currentUrl());
    });
    window.addShortcut(ui::ControlModifier, ui::key::Tab, [this] {
        setCurrentTab((m_currentTab + 1) % std::max(1, tabCount()));
    });
    window.addShortcut(ui::ControlModifier | ui::ShiftModifier, ui::key::Tab, [this] {
        setCurrentTab((m_currentTab + tabCount() - 1) % std::max(1, tabCount()));
    });
    window.addShortcut(ui::ControlModifier, 'f', [this] { m_pathBar->openSearch(); });
    window.addShortcut(ui::ControlModifier, 'n', [this] { newBrowserWindow(); });
    window.addShortcut(ui::ControlModifier, ',', [this] { showOptions(OptionsPage::Settings); });
    window.addShortcut(ui::ControlModifier, 'j', [this] { showOptions(OptionsPage::View); });
    window.addShortcut(ui::ControlModifier | ui::ShiftModifier, 'p', [this] { runToolbarAction(Preferences::PreviewAction); });
    window.addShortcut(ui::ControlModifier | ui::AltModifier, 's', [] {
        auto& p=Preferences::instance(); p.setShowSidebar(!p.showSidebar());
    });
    window.addShortcut(ui::ControlModifier | ui::ShiftModifier, 'g', [this] { m_pathBar->openEditor(); });
    window.addShortcut(ui::ControlModifier, '1', [this] { chooseView(Preferences::Grid); });
    window.addShortcut(ui::ControlModifier, '2', [this] { chooseView(Preferences::List); });
    window.addShortcut(ui::ControlModifier, '3', [this] { chooseView(Preferences::Columns); });
    window.addShortcut(ui::ControlModifier, '4', [this] { chooseView(Preferences::Gallery); });
    window.addShortcut(ui::ControlModifier, '/', [] {
        auto& preferences = Preferences::instance();
        preferences.setShowStatusBar(!preferences.showStatusBar());
    });
    window.addShortcut(ui::ControlModifier | ui::AltModifier, 'p', [] {
        auto& preferences = Preferences::instance();
        preferences.setShowPathBar(!preferences.showPathBar());
    });
}

static bool onVolume(const std::string& path, const std::string& root)
{
    return path == root || path.starts_with(root + '/');
}

void FolderWindow::updateMounts()
{
    const PlacesModel& places = m_sidebar->places();
    std::set<std::string> mounts;
    for (int i = 0; i < places.count(); ++i) {
        const auto& place = places.at(i);
        if (place.isDevice() && place.accessible && place.path() != "/")
            mounts.insert(place.path());
    }

    for (const std::string& root : m_mounts) {
        if (mounts.contains(root))
            continue;
        for (int i = tabCount() - 1; i >= 0; --i) {
            if (onVolume(m_tabs[size_t(i)].page->currentUrl(), root))
                closeTab(i);
        }
    }
    m_mounts = std::move(mounts);
}

void FolderWindow::recoverFolder(FolderPage* page)
{
    std::string path = page->currentUrl();
    std::string removed;
    std::error_code error;
    while (path != "/" && !std::filesystem::is_directory(path, error)) {
        // The filesystem can disappear before the sidebar reports the unmount.
        if (m_mounts.contains(path))
            return;
        removed = path;
        path = parentPath(path);
    }
    if (!removed.empty())
        page->model().recoverFolder(path, removed);
}

void FolderWindow::openTab(const std::string& url)
{
    openTabSelecting({url, {}, {}, {}});
}

void FolderWindow::openTabSelecting(const FolderPage::Start& start, int index)
{
    auto page = std::make_unique<FolderPage>(this, start);
    FolderPage* raw = page.get();
    m_root->pages->addChild(std::move(page));
    if (m_kind == Kind::DiskImage)
        raw->model().setOpensFoldersInWindows(true);

    Tab tab {raw, {}};
    tab.subscriptions.push_back(raw->folderRemoved.connect([this, raw] { recoverFolder(raw); }));
    tab.subscriptions.push_back(raw->currentUrlChanged.connect([this, raw] {
        if (currentPage() == raw)
            syncNavigation();
        updateTabBar();
        if (m_kind == Kind::DiskImage)
            updateTitle();
    }));
    tab.subscriptions.push_back(raw->model().historyChanged.connect([this, raw] {
        if (currentPage() == raw)
            updateHeader();
    }));
    tab.subscriptions.push_back(raw->model().notification.connect([this](const std::string& message) {
        notify(message);
    }));
    tab.subscriptions.push_back(raw->model().countChanged.connect([this, raw] {
        if (currentPage() == raw) {
            m_root->trashBar->requestLayout();
            updateFooter();
        }
    }));
    tab.subscriptions.push_back(raw->model().selectionChanged.connect([this, raw] {
        if (currentPage() == raw)
            updateFooter();
    }));
    tab.subscriptions.push_back(raw->model().statusChanged.connect([this, raw] {
        if (currentPage() == raw)
            updateFooter();
    }));
    tab.subscriptions.push_back(raw->model().searchChanged.connect([this, raw] {
        if (currentPage() == raw)
            updateHeader();
        updateTabBar();
    }));
    tab.subscriptions.push_back(raw->arrangementChanged.connect([this, raw] {
        fitToArrangement(raw);
        if (currentPage() == raw)
            updateHeader();
    }));
    raw->onOpenInNewTab = [this](const std::string& url) {
        if (m_kind == Kind::DiskImage)
            openFolders({url});
        else
            openTab(url);
    };
    raw->onCloseRequested = [this] { closeTab(m_currentTab); };
    raw->onRequestPathEditor = [this] {
        if (m_kind != Kind::DiskImage)
            m_pathBar->openEditor();
    };
    raw->onContextMenu = [this](ui::PointF position) { showContextMenu(position); };

    insertTab(std::move(tab), index < 0 || index > int(m_tabs.size()) ? int(m_tabs.size()) : index);
}

void FolderWindow::fitToArrangement(FolderPage* page)
{
    // A disk image's window opens at the size it was made for: only the
    // window's first folder, once.
    const ArrangedFolder* arranged = page->arrangement();
    if (m_fitted || !arranged || tabCount() != 1 || page->model().canGoBack())
        return;
    const ui::SizeF content = arranged->contentSize();
    if (content.width <= 0 || content.height <= 0)
        return;
    m_fitted = true;
    m_fittedSize = fittedSize(content);
    if (m_kind == Kind::DiskImage)
        m_root->header->setMaximizeEnabled(false);
    // The configure that activates a new window still carries the size it
    // opened at, and would undo one asked for before it.
    if (m_window->isActive())
        applyFittedSize();
}

ui::SizeF FolderWindow::fittedSize(ui::SizeF content) const
{
    if (m_kind == Kind::DiskImage)
        return {content.width, content.height + kHeaderInset};
    return {std::max(kMinimumWidth, content.width + m_root->sidebarWidth),
            content.height + headerHeight() + m_root->footer->heightHint()};
}

void FolderWindow::applyFittedSize()
{
    if (m_fittedSize.width <= 0)
        return;
    if (m_kind == Kind::DiskImage)
        m_window->setMinimumSize(m_fittedSize);
    else
        m_window->setMinimumSize({kMinimumWidth, std::min(500.0, m_fittedSize.height)});
    m_window->resize(m_fittedSize);
    m_fittedSize = {};
}

void FolderWindow::insertTab(Tab tab, int index)
{
    const int at = std::clamp(index, 0, int(m_tabs.size()));
    const std::string title = tab.page->tabTitle();
    m_tabs.insert(m_tabs.begin() + at, std::move(tab));
    m_tabBar->insertTab(at, title);
    m_currentTab = at;
    syncNavigation();
}

// Opens the tab in a window of its own, which follows the pointer until it is
// dropped; Escape puts the tab back. `position` is the pointer in this window.
void FolderWindow::detachTab(int index, ui::PointF position)
{
    if (index < 0 || index >= tabCount() || tabCount() < 2 || m_detachedTab) {
        m_tabBar->cancelDetach();
        return;
    }

    m_detaching = true;
    m_detachedIndex = index;
    m_detachedTab = std::move(m_tabs[size_t(index)]);
    m_tabs.erase(m_tabs.begin() + index);
    m_tabBar->removeTab(index);
    m_currentTab = std::max(0, m_currentTab - (index <= m_currentTab ? 1 : 0));
    FolderPage* page = m_detachedTab->page;
    page->setVisible(false);
    syncNavigation();

    const FolderModel::TabState state = page->model().tabState();
    FolderWindow* detached = m_host->openFolderWindow({page->currentUrl(), state.selection, state.back, state.forward},
                                                      m_window.get());
    const auto putBack = [this] {
        Tab tab = std::move(*m_detachedTab);
        m_detachedTab.reset();
        m_detachedWindow = nullptr;
        m_detaching = false;
        insertTab(std::move(tab), m_detachedIndex);
    };
    if (!detached) {
        putBack();
        return;
    }
    m_detachedWindow = detached;

    // The pointer stays over the new window's header, as far across as it
    // is over this one.
    ui::DragSource source;
    source.mimeTypes = {kTabMimeType};
    source.data = [](const std::string&) { return std::string(); };
    source.actions = ui::MoveAction;
    source.attachedWindow = &detached->window();
    source.attachedOffset = {std::min(position.x, detached->window().size().width - 1), kHeaderInset / 2};
    source.context = detached;

    // Escape puts the tab back; let go anywhere, it stays in its window.
    source.onEnded = [this, alive = m_alive, detached, detachedAlive = detached->m_alive,
                      putBack](ui::DropAction, bool dropped) {
        if (!*alive)
            return;
        m_detaching = false;
        const bool open = *detachedAlive && !detached->m_closed;
        if (m_detachedTab && !dropped && open) {
            detached->close();
            putBack();
            return;
        }
        if (m_detachedTab) {
            std::shared_ptr<ui::View> gone = m_root->pages->takeChild(m_detachedTab->page);
            base::EventLoop::current()->post([gone] {});
            m_detachedTab.reset();
        }
        m_detachedWindow = nullptr;
        updateHeader();
        if (open)
            detached->window().activate();
    };

    if (!m_tabBar->startDrag(std::move(source))) {
        detached->close();
        putBack();
        return;
    }
    updateHeader();
}

// Takes the tab of a window pulled out of another, which closes; the window
// it came from gets its own tab back as it was.
void FolderWindow::adoptTab(FolderWindow* source, int index)
{
    if (index < 0)
        index = tabCount();
    if (m_detachedTab && m_detachedWindow == source) {
        Tab tab = std::move(*m_detachedTab);
        m_detachedTab.reset();
        m_detachedWindow = nullptr;
        insertTab(std::move(tab), index);
    } else if (FolderPage* page = source->currentPage()) {
        const FolderModel::TabState state = page->model().tabState();
        openTabSelecting({page->currentUrl(), state.selection, state.back, state.forward}, index);
    }
    source->close();
    updateHeader();
    m_window->activate();
}

void FolderWindow::setIncoming(bool incoming)
{
    m_incoming = incoming;
    updateHeader();
}

void FolderWindow::showTabMenu(int index, ui::PointF position)
{
    if (index < 0 || index >= tabCount())
        return;
    m_menu = std::make_unique<ui::Menu>();
    m_menu->addItem(tr("Open In New Tab"), [this, index] {
        if (index < tabCount())
            openTab(m_tabs[size_t(index)].page->currentUrl());
    });
    m_menu->addItem(tr("Close Tab"), [this, index] { closeTab(index); });
    m_menu->popup(m_window.get(), position);
}

void FolderWindow::closeTab(int index)
{
    if (index < 0 || index >= int(m_tabs.size()))
        return;
    if (m_tabs.size() == 1) {
        close();
        return;
    }
    FolderPage* page = m_tabs[size_t(index)].page;
    m_tabs.erase(m_tabs.begin() + index);
    m_tabBar->removeTab(index);
    m_currentTab = std::max(0, m_currentTab - (index <= m_currentTab ? 1 : 0));
    std::shared_ptr<ui::View> gone = m_root->pages->takeChild(page);
    base::EventLoop::current()->post([gone] {});
    syncNavigation();
}

void FolderWindow::setCurrentTab(int index)
{
    if (index < 0 || index >= int(m_tabs.size()) || index == m_currentTab)
        return;
    m_currentTab = index;
    syncNavigation();
    if (FolderPage* page = currentPage())
        page->activatePreview();
}

void FolderWindow::moveTab(int from, int to)
{
    const int count = int(m_tabs.size());
    if (from == to || from < 0 || to < 0 || from >= count || to >= count)
        return;
    FolderPage* active = currentPage();
    Tab tab = std::move(m_tabs[size_t(from)]);
    m_tabs.erase(m_tabs.begin() + from);
    m_tabs.insert(m_tabs.begin() + to, std::move(tab));
    m_tabBar->moveTab(from, to);
    for (size_t i = 0; i < m_tabs.size(); ++i) {
        if (m_tabs[i].page == active)
            m_currentTab = int(i);
    }
    syncNavigation();
}

void FolderWindow::syncNavigation()
{
    FolderPage* page = currentPage();
    if (!page)
        return;
    for (const Tab& tab : m_tabs) {
        tab.page->setVisible(tab.page == page);
        tab.page->refreshExtras();
    }
    m_pathBar->setFolderModel(&page->model());
    if (!m_archivePassword)
        m_archivePassword = std::make_unique<ArchivePasswordPrompt>();
    m_archivePassword->setModel(&page->model(), m_window.get());
    m_pathBar->closeEditor();
    m_sidebar->updateSelection(page->currentUrl());
    m_pathBar->updateUrl(page->currentUrl());
    updateTabBar();
    updateHeader();
    page->focusView();
}

void FolderWindow::updateTabBar()
{
    for (int i = 0; i < tabCount() && i < m_tabBar->count(); ++i) {
        const std::string title = m_tabs[size_t(i)].page->tabTitle();
        if (m_tabBar->tabTitle(i) != title)
            m_tabBar->setTabTitle(i, title);
    }
    if (m_tabBar->currentIndex() != m_currentTab)
        m_tabBar->setCurrentIndex(m_currentTab);
}

double FolderWindow::headerHeight() const
{
    return m_root->barsHeight();
}

void FolderWindow::updateHeader()
{
    FolderPage* page = currentPage();
    if (!page)
        return;
    FolderModel& model = page->model();
    m_back->setEnabled(model.canGoBack());
    m_forward->setEnabled(model.canGoForward());
    m_root->row->viewMode->updateMode(page->arrangement() != nullptr, page->viewMethod());

    // A tab being dragged out or in keeps the bar up even with one tab, so
    // it can be dragged back.
    m_root->tabsShown = m_tabs.size() > 1 || m_incoming || m_detaching;
    m_root->scopeShown = !model.searchText().empty();
    m_root->trashShown = model.isTrash() && model.searchText().empty();
    m_root->scopeBar->setModel(&model, page->folderName());
    m_root->trashBar->setModel(&model);
    const double height = headerHeight();
    for (const Tab& tab : m_tabs)
        tab.page->setHeaderHeight(height);
    updateFooter();
    m_root->requestLayout();
}

void FolderWindow::updateFooter()
{
    FolderPage* page = currentPage();
    if (!page || m_kind == Kind::DiskImage)
        return;
    const Preferences& preferences = Preferences::instance();
    const double oldHeight = m_root->footer->heightHint();
    m_root->footer->update(page->model(), preferences.showPathBar(), preferences.showStatusBar());
    if (m_root->footer->heightHint() != oldHeight)
        m_root->requestLayout();
}

void FolderWindow::updateBackground()
{
    const bool active = m_window->isActive();
    m_window->setBackgroundColor(active ? ui::ColorId::TranslucentWindowBackground
                                        : ui::ColorId::TranslucentWindowBackgroundInactive);
    updateBlur();
    // Views colour their text by it as they lay out.
    m_window->requestLayout();
}

void FolderWindow::updateBlur()
{
    const ui::SizeF size = m_window->size();
    const double left = m_root->standalone || !Preferences::instance().showSidebar()
            ? 0
            : (m_root->sidebar->geometry().width > 0 ? m_root->sidebar->geometry().width : m_root->sidebarWidth);
    if (left <= 0 || size.width <= 0 || size.height <= 0) {
        m_window->setBackgroundBlur({}, 0);
        return;
    }
    const double radius = ui::Theme::current().windowRadius;
    // Extend past the sidebar divider by the corner radius so the opaque
    // content pane hides the right rounded corners cleanly.
    m_window->setBackgroundBlur({0, 0, std::min(size.width, left + radius), size.height}, radius);
}

void FolderWindow::showContextMenu(ui::PointF position)
{
    FolderPage* page = currentPage();
    if (!page)
        return;
    m_menu = createFolderMenu(page->model());
    m_menu->popup(m_window.get(), position);
}

void FolderWindow::chooseView(int mode)
{
    if (auto* page=currentPage()) page->setViewMethod(mode);
}
void FolderWindow::newBrowserWindow()
{
    if (auto* page=currentPage()) {
        const auto location=Preferences::instance().newWindowLocation();
        page->model().openInNewWindow(location.empty() ? page->currentUrl() : FolderModel::resolve(location));
    }
}
void FolderWindow::showOptions(OptionsPage options)
{
    if (m_kind != Kind::Browser) return;
    if (m_optionsWindow) {
        m_optionsWindow->activate();
        return;
    }
    m_optionsWindow=browserOptions(m_window.get(),options,currentPage() ? currentPage()->currentUrl() : std::string(),[this] {
        // A Wayland toplevel is unmapped when destroyed, not merely hidden.
        // Defer destruction beyond the button's own event callback.
        std::shared_ptr<ui::Window> gone(std::move(m_optionsWindow));
        if (gone) {
            gone->hide();
            base::EventLoop::current()->post([gone]{});
        }
    });
    m_optionsWindow->show();
}
void FolderWindow::runToolbarAction(int flag)
{
    auto* page=currentPage();
    if (!page) return;
    auto& model=page->model();
    model.prepareContextMenu();
    if (flag==Preferences::NewFolder && model.action("newFolder").enabled) model.newFolder();
    else if (flag==Preferences::Info) model.openPropertiesDialog();
    else if (flag==Preferences::Terminal) model.openInTerminal();
    else if (flag==Preferences::Connect) m_sidebar->connectToServer();
    else if (flag==Preferences::PreviewAction) {
        auto& p=Preferences::instance(); p.setShowPreview(!p.showPreview());
    }
}
void FolderWindow::showToolbarActions()
{
    m_menu=std::make_unique<ui::Menu>();
    const int mask=Preferences::instance().toolbarActions();
    for (const auto& [label, flag] : std::vector<std::pair<std::string,int>>{
            {tr("New Folder"), Preferences::NewFolder},{tr("Get Info"), Preferences::Info},
            {tr("Open in Terminal"), Preferences::Terminal},{tr("Preview"), Preferences::PreviewAction},
            {tr("Connect to Server"), Preferences::Connect}}) {
        if (mask & flag) m_menu->addItem(label, [this,flag]{ runToolbarAction(flag); });
    }
    auto* more=m_root->row->more;
    m_menu->popup(m_window.get(),more->mapToWindow({0,more->geometry().height}));
}

void FolderWindow::showAbout()
{
    if (m_aboutDialog) {
        m_aboutDialog->show();
        return;
    }

    m_aboutDialog = std::make_unique<ui::AboutDialog>(m_window.get());
    m_aboutDialog->setName(tr("Files"));
    m_aboutDialog->setDescription(tr("Browses and organizes your files."));
    m_aboutDialog->setIconSource("system-file-manager");
    m_aboutDialog->onClosed = [this] {
        std::shared_ptr<ui::AboutDialog> doomed(std::move(m_aboutDialog));
        base::EventLoop::current()->post([doomed] {});
    };
    m_aboutDialog->show();
}

void FolderWindow::buildMainMenu()
{
    // Starts reading the shortcut convention, which some rows' keys follow.
    ui::commandKeys();
    m_window->setMainMenu(nullptr);
    m_mainMenu = std::make_unique<ui::Menu>();
    const uint32_t control = ui::ControlModifier;
    const uint32_t shift = ui::ShiftModifier;
    const uint32_t alt = ui::AltModifier;
    const auto onPage = [this](std::function<void(FolderPage&)> action) {
        return [this, action] {
            if (FolderPage* page = currentPage())
                action(*page);
        };
    };
    const auto onAction = [this](const std::string& name) {
        return [this, name] {
            if (FolderPage* page = currentPage())
                triggerAction(page->model(), name);
        };
    };
    // A row that shows and does what the folder's action of that name does.
    struct ActionRow
    {
        ui::Menu* menu;
        size_t index;
        std::string name;
    };
    auto actionRows = std::make_shared<std::vector<ActionRow>>();
    const auto addAction = [&](ui::Menu* menu, const std::string& name) {
        const size_t index = menu->addItem(name, onAction(name));
        actionRows->push_back({menu, index, name});
        return index;
    };
    const auto prepare = [this, actionRows] {
        FolderPage* page = currentPage();
        if (!page)
            return;
        FolderModel& model = page->model();
        model.prepareContextMenu();
        // Without a selection the folder's actions apply to the folder itself;
        // these act on selected items only.
        static const std::set<std::string> onSelection {"open", "openWith", "showInFolder", "rename",
                                                        "compress", "trash", "restore", "del"};
        for (const ActionRow& row : *actionRows) {
            const FolderModel::Action& action = model.action(row.name);
            row.menu->setItemText(row.index, action.text);
            row.menu->setItemVisible(row.index, action.visible);
            row.menu->setItemEnabled(row.index, action.enabled && (model.hasSelection() || !onSelection.count(row.name)));
        }
    };

    ui::Menu* application = m_mainMenu->addSubmenu(tr("Files"));
    application->setRole(ui::MenuRole::Application);
    application->addItem(tr("About Files"), [this] { showAbout(); });
    if (m_kind==Kind::Browser) {
        const auto settings=application->addItem(tr("Settings…"),[this]{ showOptions(OptionsPage::Settings); });
        application->setItemKeyEquivalent(settings,",",control);
    }
    application->addSeparator();
    application->addItem(tr("Hide Files"), [this] { m_window->hideApplication(); });

    // A disk image's window has no tabs, path bar or search field.
    const bool browser = m_kind == Kind::Browser;
    ui::Menu* file = m_mainMenu->addSubmenu(tr("File"));
    const size_t newWindow = file->addItem(tr("New Window"), [this] { newBrowserWindow(); });
    if (browser) {
        file->setItemKeyEquivalent(newWindow, "n", control);
        const size_t newTabRow = file->addItem(tr("New Tab"), onPage([this](FolderPage& page) { openTab(page.currentUrl()); }));
        file->setItemKeyEquivalent(newTabRow, "t", control);
    }
    const size_t newFolder = addAction(file, "newFolder");
    file->setItemKeyEquivalent(newFolder, "n", control | shift);
    addAction(file, "newTextFile");
    file->addSeparator();
    const size_t open = addAction(file, "open");
    file->setItemKeyEquivalent(open, "o", control);
    addAction(file, "openWith");
    addAction(file, "showInFolder");
    file->addSeparator();
    const size_t properties = addAction(file, "properties");
    const size_t rename = addAction(file, "rename");
    file->setItemKeyEquivalent(rename, "F2", 0);
    addAction(file, "compress");
    file->addSeparator();
    const size_t trash = addAction(file, "trash");
    addAction(file, "restore");
    const size_t deleteRow = addAction(file, "del");
    file->setItemKeyEquivalent(deleteRow, "Delete", 0);
    addAction(file, "emptyTrash");
    file->addSeparator();
    if (browser) {
        const size_t find = file->addItem(tr("Find"), [this] { m_pathBar->openSearch(); });
        file->setItemKeyEquivalent(find, "f", control);
        file->addSeparator();
    }
    const size_t closeRow = browser ? file->addItem(tr("Close Tab"), [this] { closeTab(m_currentTab); })
                                    : file->addItem(tr("Close Window"), [this] { close(); });
    file->setItemKeyEquivalent(closeRow, "w", control);
    file->onAboutToShow = [prepare, file, properties, trash, rename] {
        prepare();
        // The folder's keys differ between the two shortcut conventions.
        if (ui::commandKeys()) {
            file->setItemKeyEquivalent(rename, "F2", 0);
            file->setItemKeyEquivalent(properties, "i", ui::ControlModifier);
            file->setItemKeyEquivalent(trash, "BackSpace", ui::ControlModifier);
        } else {
            file->setItemKeyEquivalent(rename, "F2", 0);
            file->setItemKeyEquivalent(properties, "Return", ui::AltModifier);
            file->setItemKeyEquivalent(trash, "Delete", 0);
        }
    };

    ui::Menu* edit = m_mainMenu->addSubmenu(tr("Edit"));
    const size_t undo = addAction(edit, "undo");
    edit->setItemKeyEquivalent(undo, "z", control);
    const size_t redo = addAction(edit, "redo");
    edit->setItemKeyEquivalent(redo, "z", control | shift);
    edit->addSeparator();
    const size_t cut = addAction(edit, "cut");
    edit->setItemKeyEquivalent(cut, "x", control);
    const size_t copy = addAction(edit, "copy");
    edit->setItemKeyEquivalent(copy, "c", control);
    const size_t paste = addAction(edit, "paste");
    edit->setItemKeyEquivalent(paste, "v", control);
    const size_t selectAll = edit->addItem(tr("Select All"), onPage([](FolderPage& page) { page.model().selectAll(); }));
    edit->setItemKeyEquivalent(selectAll, "a", control);
    edit->onAboutToShow = prepare;

    ui::Menu* view = m_mainMenu->addSubmenu(tr("View"));
    const size_t icons = view->addItem(tr("as Icons"), [this] { chooseView(Preferences::Grid); });
    const size_t list = view->addItem(tr("as List"), [this] { chooseView(Preferences::List); });
    std::optional<size_t> columnRow, galleryRow, sidebarRow, previewRow;
    std::optional<size_t> pathRow;
    std::optional<size_t> statusRow;
    if (browser) {
        view->setItemKeyEquivalent(icons, "1", control);
        view->setItemKeyEquivalent(list, "2", control);
        columnRow=view->addItem(tr("as Columns"),[this]{ chooseView(Preferences::Columns); });
        galleryRow=view->addItem(tr("as Gallery"),[this]{ chooseView(Preferences::Gallery); });
        view->setItemKeyEquivalent(*columnRow,"3",control);
        view->setItemKeyEquivalent(*galleryRow,"4",control);
        const auto opts=view->addItem(tr("Show View Options"),[this]{ showOptions(OptionsPage::View); });
        view->setItemKeyEquivalent(opts,"j",control);
        view->addItem(tr("Customize Toolbar…"),[this]{ showOptions(OptionsPage::Toolbar); });
        sidebarRow=view->addItem(tr("Show Sidebar"),[]{ auto& p=Preferences::instance();p.setShowSidebar(!p.showSidebar()); });
        view->setItemKeyEquivalent(*sidebarRow,"s",control|alt);
        previewRow=view->addItem(tr("Show Preview"),[this]{ runToolbarAction(Preferences::PreviewAction); });
        view->setItemKeyEquivalent(*previewRow,"p",control|shift);
        view->addSeparator();
        pathRow = view->addItem(tr("Show Path Bar"), [] {
            auto& preferences = Preferences::instance();
            preferences.setShowPathBar(!preferences.showPathBar());
        });
        view->setItemKeyEquivalent(*pathRow, "p", control | alt);
        statusRow = view->addItem(tr("Show Status Bar"), [] {
            auto& preferences = Preferences::instance();
            preferences.setShowStatusBar(!preferences.showStatusBar());
        });
        view->setItemKeyEquivalent(*statusRow, "/", control);
    }
    view->addSeparator();
    ui::Menu* sort = view->addSubmenu(tr("Sort By"));
    view->addSeparator();
    const size_t hidden = addAction(view, "showHidden");
    view->addSeparator();
    const size_t refresh = view->addItem(tr("Refresh"), onPage([](FolderPage& page) { page.model().refresh(); }));
    view->setItemKeyEquivalent(refresh, "F5", 0);
    view->onAboutToShow = [this, prepare, view, icons, list, hidden, pathRow, statusRow, columnRow, galleryRow, sidebarRow, previewRow] {
        prepare();
        const Preferences& preferences = Preferences::instance();
        const int mode=currentPage()?currentPage()->viewMethod():preferences.viewMethod();
        view->setItemChecked(icons, mode==Preferences::Grid);
        view->setItemChecked(list, mode==Preferences::List);
        if (columnRow) view->setItemChecked(*columnRow,mode==Preferences::Columns);
        if (galleryRow) view->setItemChecked(*galleryRow,mode==Preferences::Gallery);
        if (sidebarRow) view->setItemText(*sidebarRow,preferences.showSidebar()?tr("Hide Sidebar"):tr("Show Sidebar"));
        if (previewRow) view->setItemText(*previewRow,preferences.showPreview()?tr("Hide Preview"):tr("Show Preview"));
        if (pathRow)
            view->setItemText(*pathRow, preferences.showPathBar() ? tr("Hide Path Bar") : tr("Show Path Bar"));
        if (statusRow)
            view->setItemText(*statusRow, preferences.showStatusBar() ? tr("Hide Status Bar") : tr("Show Status Bar"));
        if (ui::commandKeys())
            view->setItemKeyEquivalent(hidden, ".", ui::ControlModifier | ui::ShiftModifier);
        else
            view->setItemKeyEquivalent(hidden, "h", ui::ControlModifier);
    };
    sort->onAboutToShow = [this, sort] {
        sort->clear();
        FolderPage* page = currentPage();
        const bool trash = page && page->model().isTrash();
        Preferences& preferences = Preferences::instance();
        const auto url=page?page->currentUrl():std::string();
        const int sortMode = trash ? preferences.trashSortMode() : preferences.optionsFor(url).sort;
        const auto sortItem = [&](const std::string& text, int mode) {
            const size_t index = sort->addItem(text, [trash, mode, url] {
                Preferences& preferences = Preferences::instance();
                if (trash)
                    preferences.setTrashSort(mode, preferences.trashSortDesc());
                else
                    preferences.setSortFor(url,mode,preferences.optionsFor(url).descending);
            });
            sort->setItemChecked(index, sortMode == mode);
        };
        sortItem(tr("Name"), Preferences::Name);
        if (trash)
            sortItem(tr("Original Location"), Preferences::OriginalPath);
        sortItem(trash ? tr("Date Deleted") : tr("Date"), trash ? Preferences::DeletionTime : Preferences::ModifiedTime);
        if (!trash)
            sortItem(tr("Type"), Preferences::Type);
        sortItem(tr("Size"), Preferences::Size);
    };

    ui::Menu* go = m_mainMenu->addSubmenu(tr("Go"));
    const size_t back = go->addItem(tr("Back"), onPage([](FolderPage& page) { page.goBack(); }));
    const size_t forward = go->addItem(tr("Forward"), onPage([](FolderPage& page) { page.goForward(); }));
    const size_t enclosing = go->addItem(tr("Enclosing Folder"), onPage([](FolderPage& page) { page.model().up(); }));
    go->addSeparator();
    if (browser) {
        const size_t location = go->addItem(tr("Go to Location…"), [this] { m_pathBar->openEditor(); });
        go->setItemKeyEquivalent(location, "g", control | shift);
    }
    const size_t server = go->addItem(tr("Connect to Server…"), [this] { m_sidebar->connectToServer(); });
    go->setItemKeyEquivalent(server, "k", control);
    go->onAboutToShow = [this, go, back, forward, enclosing, alt] {
        FolderPage* page = currentPage();
        go->setItemEnabled(back, page && page->model().canGoBack());
        go->setItemEnabled(forward, page && page->model().canGoForward());
        const bool command = ui::commandKeys();
        go->setItemKeyEquivalent(back, command ? "[" : "Left", command ? ui::ControlModifier : alt);
        go->setItemKeyEquivalent(forward, command ? "]" : "Right", command ? ui::ControlModifier : alt);
        go->setItemKeyEquivalent(enclosing, "Up", command ? ui::ControlModifier : alt);
    };

    ui::Menu* windowMenu = m_mainMenu->addSubmenu(tr("Window"));
    windowMenu->setRole(ui::MenuRole::Windows);
    windowMenu->addItem(tr("Minimize"), [this] { m_window->minimize(); });
    const size_t zoom = windowMenu->addItem(tr("Zoom"), [this] { m_window->setMaximized(!m_window->states().maximized); });
    if (!browser) {
        windowMenu->onAboutToShow = [this, windowMenu, zoom] {
            windowMenu->setItemEnabled(zoom, !m_fitted);
        };
        m_window->setMainMenu(m_mainMenu.get());
        return;
    }
    windowMenu->addSeparator();
    const size_t previousTab = windowMenu->addItem(tr("Show Previous Tab"), [this] {
        setCurrentTab((m_currentTab + tabCount() - 1) % std::max(1, tabCount()));
    });
    windowMenu->setItemKeyEquivalent(previousTab, "Tab", control | shift);
    const size_t nextTab = windowMenu->addItem(tr("Show Next Tab"), [this] {
        setCurrentTab((m_currentTab + 1) % std::max(1, tabCount()));
    });
    windowMenu->setItemKeyEquivalent(nextTab, "Tab", control);
    windowMenu->onAboutToShow = [this, windowMenu, previousTab, nextTab] {
        windowMenu->setItemEnabled(previousTab, tabCount() > 1);
        windowMenu->setItemEnabled(nextTab, tabCount() > 1);
    };

    m_window->setMainMenu(m_mainMenu.get());
}

void FolderWindow::openFolders(const std::vector<std::string>& paths)
{
    m_host->openFolders(paths);
}

void FolderWindow::showProperties(const FileItemList& items)
{
    m_host->showProperties(items, m_window.get());
}

void FolderWindow::showOpenWith(const std::string& url)
{
    m_host->showOpenWith(url, m_window.get());
}

void FolderWindow::confirmDelete(const std::vector<std::string>& urls)
{
    m_host->confirmDelete(urls, m_window.get());
}

void FolderWindow::confirmEmptyTrash()
{
    m_host->confirmEmptyTrash(m_window.get());
}

void FolderWindow::confirmLaunch(const std::string& path)
{
    m_host->confirmLaunch(path, m_window.get());
}

void FolderWindow::notify(const std::string& message)
{
    m_toast->show(message, std::chrono::milliseconds(3000));
}

void FolderWindow::openDiskImageWindow(const std::string& path)
{
    m_host->openDiskImageWindow(path);
}

} // namespace fm
