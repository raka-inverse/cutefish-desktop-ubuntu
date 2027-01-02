// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "views/folderpage.h"
#include "views/previewclient.h"
#include "views/browserextras.h"
#include "core/thumbnails.h"
#include "core/mounts.h"
#include "core/preferences.h"
#include "core/standardfolders.h"
#include "model/foldermodel.h"
#include "views/gridview.h"
#include "views/listview.h"
#include "views/pathbar.h"
#include "views/style.h"

#include "base/event_loop.h"
#include "base/i18n.h"
#include "base/url.h"
#include "ui/header_backdrop.h"
#include "ui/keys.h"
#include "ui/label.h"
#include "ui/painter.h"
#include "ui/shortcut_convention.h"
#include "ui/cell_layout.h"
#include "ui/theme.h"
#include "ui/sidebar_divider.h"
#include "ui/color_provider.h"

#include <algorithm>

using cutefish::i18n::format;
using cutefish::i18n::tr;

namespace fm {

static constexpr double kSmallSpacing = 6;
static constexpr double kLargeSpacing = 12;

class ColumnTrack : public ui::View {
public:
    double total = 0, offset = 0;
    std::function<void(double)> onSlide;
    bool acceptsPointer() const override { return true; }
protected:
    void paint(ui::Painter& p) override {
        const double w = geometry().width;
        if (total>w && w>0) p.fillRect({offset*w/total,2,w*w/total,6},ui::Theme::current().disabledText);
    }
    void pointerPress(const ui::PointerEvent& e) override {
        if (e.button == ui::MouseButton::Left) pointerMove(e);
    }
    void pointerMove(const ui::PointerEvent& e) override {
        const double w=geometry().width;
        if (onSlide && w>0) onSlide(e.position.x*total/w-w/2);
    }
};

class GalleryDivider : public ui::View {
public:
    std::function<void(double)> onDrag;
    std::function<void()> finish;
    bool acceptsPointer() const override { return true; }
    ui::CursorShape cursorShape() const override { return ui::CursorShape::ResizeVertical; }
protected:
    void paint(ui::Painter& p) override {
        p.fillRect({0, 3, geometry().width, 1}, ui::color(ui::ColorId::Separator));
        p.fillRect({std::max(0.,geometry().width/2-16), 2, 32, 3}, ui::color(ui::ColorId::Separator));
    }
    void pointerPress(const ui::PointerEvent& e) override {
        if (e.button == ui::MouseButton::Left) dragging = true;
    }
    void pointerMove(const ui::PointerEvent& e) override {
        if (dragging && onDrag) onDrag(mapToWindow(e.position).y);
    }
    void pointerRelease(const ui::PointerEvent&) override { if (dragging && finish) finish(); dragging = false; }
private:
    bool dragging = false;
};

FolderPage::FolderPage(FolderModelHost* host, const Start& start)
    : m_model(std::make_unique<FolderModel>(host))
    , m_preview(std::make_unique<PreviewClient>())
{
    setName("folderPage");
    setClipsChildren(true);

    m_noResults = addChild<ui::Label>(tr("No Results"));
    m_noResults->setFontSize(15 * 4.0 / 3);
    m_noResults->setVisible(false);

    FolderModel& model = *m_model;
    m_summary = addChild<FileSummary>(model);
    auto* divider = addChild<GalleryDivider>();
    m_galleryDivider = divider;
    m_galleryFraction=Preferences::instance().galleryRatio;
    divider->finish=[this]{ Preferences::instance().saveGallery(m_galleryFraction); };
    auto* track=addChild<ColumnTrack>();
    m_track=track;
    track->setVisible(false);
    track->onSlide=[this,track](double offset){
        m_shift=std::max(0.,track->total-track->geometry().width-offset);
        requestLayout();
    };
    divider->setVisible(false);
    divider->onDrag = [this](double y) {
        const double available = geometry().height - m_headerHeight;
        if (available < 240) return;
        m_galleryFraction = std::clamp((y-mapToWindow({0,0}).y-m_headerHeight)/available, .25, .80);
        requestLayout();
    };
    m_subscriptions.push_back(model.cutChanged.connect([this] { refreshExtras(); }));
    m_subscriptions.push_back(model.selectionChanged.connect([this] { refreshExtras(); }));
    m_subscriptions.push_back(model.rowsChanged.connect([this](const ContentsChange&) { refreshExtras(); }));
    const auto applySort = [this] {
        const Preferences& preferences = Preferences::instance();
        const bool trash = m_model->isTrash();
        const auto options = preferences.optionsFor(m_model->url());
        m_model->setSortMode(trash ? preferences.trashSortMode() : options.sort);
        m_model->setSortDesc(trash ? preferences.trashSortDesc() : options.descending);
        m_model->setSortDirsFirst(preferences.foldersFirst());
    };
    m_subscriptions.push_back(Preferences::instance().changed.connect([this, applySort] {
        applySort();
        if (wantedViewMethod() != m_viewMethod)
            createView();
        applyViewOptions();
        if (m_extensions != Preferences::instance().showExtensions()) {
            m_extensions=Preferences::instance().showExtensions();
            if (m_view) m_view->retranslate();
            if (m_parentView) m_parentView->retranslate();
        }
        refreshExtras();
        requestLayout();
    }));
    m_subscriptions.push_back(MountsClient::instance().mountsChanged.connect([this] {
        // The window may open before the mount is listed.
        if (!m_arrangement)
            loadArrangement();
    }));
    m_subscriptions.push_back(model.urlChanged.connect([this, applySort] {
        watchFolder();
        applySort();
        loadArrangement();
        if (wantedViewMethod() != m_viewMethod)
            createView();
        applyViewOptions();
        updateColumns();
        refreshExtras();
        if (m_view) {
            m_view->reset();
            m_pendingViewPosition = m_model->viewPosition();
            focusView();
        }
        currentUrlChanged.emit();
    }));
    m_subscriptions.push_back(model.aboutToLeaveFolder.connect([this] {
        // Left again before the offset was reached: it still stands.
        if (m_view)
            m_model->setViewPosition(std::isnan(m_pendingViewPosition) ? m_view->contentY() : m_pendingViewPosition);
        m_pendingViewPosition = NAN;
    }));
    m_subscriptions.push_back(model.listingCompleted.connect([this] {
        restoreViewPosition(true);
        requestLayout();
    }));
    m_subscriptions.push_back(model.countChanged.connect([this] {
        restoreViewPosition(false);
        requestLayout();
    }));
    // An item asked for, such as one shown in its folder, wins over the saved offset.
    m_subscriptions.push_back(model.scrollToItem.connect([this](int) {
        m_pendingViewPosition = NAN;
    }));
    // Not a new location: the path editor keeps the keys while the scope changes.
    m_subscriptions.push_back(model.searchChanged.connect([this] {
        if (wantedViewMethod() != m_viewMethod) createView();
        applyViewOptions();
        updateColumns();
        refreshExtras();
        requestLayout();
    }));
    m_subscriptions.push_back(model.openTabRequested.connect([this](const std::string& url) {
        if (onOpenInNewTab)
            onOpenInNewTab(url);
    }));

    // Read before the window opened, for its size.
    if (start.arrangement && start.arrangement->url == start.url) {
        m_arrangement = start.arrangement;
        m_arrangementUrl = start.url;
    }
    createView();

    m_model->setUrl(start.url.empty() ? FolderModel::resolve("~") : start.url);
    if (!start.back.empty() || !start.forward.empty())
        m_model->restoreHistory(start.back, start.forward);
    if (!start.selection.empty())
        m_model->selectUrlsWhenListed(start.selection);
    if (!start.extract.empty())
        m_model->extractArchive(start.extract);
    applySort();
}

FolderPage::~FolderPage() = default;

void FolderPage::watchFolder()
{
    m_folderWatches.clear();
    // Moving an ancestor to the trash leaves the watched child unchanged.
    for (std::string path = currentUrl(); path.starts_with('/') && path != "/"; path = parentPath(path)) {
        m_folderWatches.push_back(base::FileWatch::directory(path, [this](const std::string& name) {
            if (name.empty())
                folderRemoved.emit();
        }));
    }
}

void FolderPage::activatePreview()
{
    m_preview->activate();
}

std::string FolderPage::currentUrl() const
{
    return m_model->url();
}

std::string FolderPage::folderName() const
{
    return m_model->folderName();
}

std::string FolderPage::tabTitle() const
{
    if (!m_model->searchText().empty())
        return format(tr("Searching “{text}”"), {{"text", m_model->searchText()}});
    return folderName();
}

// Under search results, where the selected result is.
// A crumb opens its folder; the result's own crumb opens its folder with it
// selected. Presses on it do not reach the rows scrolling beneath.
class SearchPathStrip : public ui::View
{
public:
    explicit SearchPathStrip(FolderPage* page)
        : m_page(page)
    {
        m_crumbs = addChild<Breadcrumbs>(false);
        m_crumbs->onItemClicked = [this](const std::string& path) {
            if (path == m_path)
                m_page->model().showInFolder();
            else
                m_page->openUrl(path);
        };
    }

    void setBackdrop(ui::ScrollView* view)
    {
        if (m_backdrop) {
            std::shared_ptr<View> old = takeChild(m_backdrop);
            base::EventLoop::current()->post([old] {});
        }
        m_backdrop = addChild<ui::HeaderBackdrop>(view, ui::HeaderBackdrop::Edge::Bottom);
        m_backdrop->setSeparatorVisible(false);
        raiseChild(m_crumbs);
    }

    void update()
    {
        m_path = m_page->model().selectedPath();
        m_crumbs->setCrumbs(m_path.empty() ? std::vector<Crumb>() : pathCrumbs(base::url::fromLocalFile(m_path)));
        m_crumbs->setVisible(!m_path.empty());
        requestLayout();
    }

    bool acceptsPointer() const override { return true; }

protected:
    void layout() override
    {
        const ui::RectF rect = localRect();
        if (m_backdrop) {
            m_backdrop->setBaseColor(ui::Theme::current().secondBackground);
            m_backdrop->setGeometry(rect);
        }
        // Crumb text then starts where the scope bar's label does.
        m_crumbs->setGeometry({kSmallSpacing / 2, 0, std::max(0.0, rect.width - kSmallSpacing / 2 - kLargeSpacing),
                               rect.height});
    }

private:
    FolderPage* m_page;
    Breadcrumbs* m_crumbs;
    ui::HeaderBackdrop* m_backdrop = nullptr;
    std::string m_path;
};

void FolderPage::retranslate()
{
    m_noResults->setText(tr("No Results"));
    m_model->retranslate();
    if (m_view)
        m_view->retranslate();
    m_pathStrip->update();
    requestLayout();
}

int FolderPage::wantedViewMethod() const
{
    if (m_arrangement) return Preferences::Grid;
    const int mode = Preferences::instance().optionsFor(m_model->url()).mode;
    // Search, trash and remote locations retain the fully supported list.
    if ((mode == Preferences::Columns || mode == Preferences::Gallery) &&
        (!m_model->url().starts_with('/') || !m_model->searchText().empty() ||
        (mode == Preferences::Columns && thumbnails::isOnMount(m_model->url()))))
        return Preferences::List;
    return mode;
}

void FolderPage::loadArrangement()
{
    const std::string url = m_model->url();
    if (url == m_arrangementUrl && (m_arrangement || m_arrangementJob.isPending()))
        return;
    m_arrangementUrl = url;
    m_arrangementJob = {};
    const bool had = bool(m_arrangement);
    m_arrangement.reset();
    if (had) {
        if (wantedViewMethod() != m_viewMethod)
            createView();
        else if (auto* grid = dynamic_cast<FolderGridView*>(m_view))
            grid->setArrangement(nullptr);
        arrangementChanged.emit();
    }

    // Only the root of a mounted disk image keeps the arrangement it was
    // made with; reading it may wait on the image, so it is read on the pool.
    // Local folders go by their path, others by their URL.
    const auto local = url.starts_with('/') ? std::optional<std::string>(url) : base::url::toLocalFile(url);
    if (!local)
        return;
    const auto trimmed = [](std::string path) {
        while (path.size() > 1 && path.ends_with('/'))
            path.pop_back();
        return path;
    };
    const std::string folder = trimmed(*local);
    const MountsClient::Mount mount = MountsClient::instance().mountAt(folder);
    if (!mount.id.starts_with("file:") || trimmed(mount.path) != folder)
        return;
    m_arrangementJob = base::runInThread(
            [url, folder] { return ArrangedFolder::read(url, folder); },
            // The job goes with the page, and its answer with it.
            [this](std::shared_ptr<const ArrangedFolder> arranged) {
                if (!arranged || arranged->url != m_model->url())
                    return;
                m_arrangement = std::move(arranged);
                if (wantedViewMethod() != m_viewMethod)
                    createView();
                else if (auto* grid = dynamic_cast<FolderGridView*>(m_view))
                    grid->setArrangement(m_arrangement);
                arrangementChanged.emit();
            });
}

void FolderPage::createView()
{
    m_viewMethod = wantedViewMethod();
    m_extensions=Preferences::instance().showExtensions();
    if (m_view) {
        std::shared_ptr<View> old = takeChild(m_view);
        base::EventLoop::current()->post([old] {});
    }

    FolderView* view;
    if (m_viewMethod != Preferences::Grid)
        view = addChild<FolderListView>(*m_model);
    else
        view = addChild<FolderGridView>(*m_model);
    if (auto* grid = dynamic_cast<FolderGridView*>(view))
        grid->setArrangement(m_arrangement);
    view->setBottomCornerRadius(ui::Theme::current().windowRadius);
    m_view = view;
    if (m_viewMethod == Preferences::Columns)
        view->onFolderClick=[this](int row){
            const auto item=m_model->item(row);
            if(item && item->isDir) openUrl(item->url);
        };
    m_preview->attach(m_model.get(), view);
    view->onContextMenu = [this](ui::PointF position) {
        if (onContextMenu)
            onContextMenu(position);
    };
    view->onAlternateActivation = [this](int row, uint32_t mods) {
        const auto item=m_model->item(row);
        if (mods != ui::ControlModifier || !item || !item->isDir || m_model->isTrash()) return false;
        if (Preferences::instance().alternateOpenInTab() && onOpenInNewTab)
            onOpenInNewTab(item->url);
        else m_model->openInNewWindow(item->url);
        return true;
    };
    view->onKeyPressed = [this](const ui::KeyEvent& event) { return handleKey(event); };

    // Inside the view, so the list's column header stays above the blur.
    m_backdrop = view->addChild<ui::HeaderBackdrop>(view);
    m_backdrop->setBaseColor(ui::Theme::current().secondBackground);
    m_backdrop->setSeparatorVisible(m_viewMethod == Preferences::Grid);
    if (!m_pathStrip) {
        m_pathStrip = addChild<SearchPathStrip>(this);
        m_subscriptions.push_back(m_model->selectionChanged.connect([this] { m_pathStrip->update(); }));
    }
    m_pathStrip->setBackdrop(view);
    raiseChild(m_pathStrip);
    raiseChild(m_noResults);
    raiseChild(m_summary);
    applyViewOptions();
    updateColumns();
    refreshExtras();
    requestLayout();
    focusView();
}

void FolderPage::setViewMethod(int mode)
{
    if (!m_arrangement)
        Preferences::instance().setViewFor(m_model->url(), mode);
}
void FolderPage::applyViewOptions()
{
    const auto options = Preferences::instance().optionsFor(m_model->url());
    if (auto* grid = dynamic_cast<FolderGridView*>(m_view))
        grid->applyIconSize(options.iconSize);
    if (auto* list = dynamic_cast<FolderListView*>(m_view))
        list->setVisibleColumns(m_viewMethod == Preferences::Columns ? 0 : options.columns);
}
void FolderPage::updateColumns()
{
    std::vector<std::string> paths;
    if (m_viewMethod==Preferences::Columns && currentUrl().starts_with('/')) {
        for (auto path=currentUrl(); path.size()>1;) {
            path=parentPath(path);
            if(path.empty()) break;
            paths.push_back(path);
            if(path==FolderModel::resolve("~")) break;
        }
        std::reverse(paths.begin(),paths.end());
    }
    m_shift=0;m_panHorizontal=false;
    while(m_chain.size()>paths.size()) {
        auto entry=m_chain.back();
        m_chain.pop_back();
        std::shared_ptr<View> old=takeChild(entry.view);
        std::shared_ptr<View> bar=takeChild(entry.divider);
        base::EventLoop::current()->post([entry,old,bar]{});
    }
    for(size_t i=0;i<paths.size();++i) {
        if(i==m_chain.size()){
            auto model=std::make_shared<FolderModel>();
            auto* list=addChild<FolderListView>(*model);
            auto* divider=addChild<ui::SidebarDivider>(140.,480.,220.);
            m_chain.push_back({model,list,divider});
            divider->onResized=divider->onFinished=[this,i](double w){
                if(i<m_chain.size()){m_chain[i].width=w;requestLayout();}
            };
            list->setName("columnParent");
            list->setVisibleColumns(0);
            list->setChooserMode(false);
            list->onFolderClick=list->onActivated=[this,model](int row){
                const auto file=model->item(row);
                if(file && file->isDir) openUrl(file->url);
                else if(file) {
                    openUrl(model->url());
                    m_model->selectUrlsWhenListed({file->url});
                }
            };
            list->onKeyPressed=[this,model](const ui::KeyEvent& e){
                if(e.key==ui::key::Left){openUrl(parentPath(model->url()));return true;}
                if(e.key!=ui::key::Right && e.key!=ui::key::Return)return false;
                auto rows=model->selectedRows();
                if(rows.size()==1){auto f=model->item(rows.front());if(f && f->isDir)openUrl(f->url);}
                return true;
            };
        }
        auto model=m_chain[i].model;
        if(model->url()!=paths[i]) model->setUrl(paths[i]);
        model->selectUrlsWhenListed({base::url::fromLocalFile(i+1<paths.size()?paths[i+1]:currentUrl())});
    }
    for(auto& e:m_chain) raiseChild(e.divider);
    raiseChild(m_summary);
    raiseChild(m_track);
    const auto pan=[this](const ui::ScrollEvent& e){
        auto* track=static_cast<ColumnTrack*>(m_track);
        if(!track->isVisible())return false;
        double dx=e.deltaX;
        if(e.stop){m_panHorizontal=false;return false;}
        if((e.modifiers & ui::ShiftModifier) && !dx) dx=e.deltaY;
        else if(!m_panHorizontal && !e.value120X && std::abs(dx)<std::abs(e.deltaY))return false;
        if(e.precise && dx!=0)m_panHorizontal=true;
        if(!e.precise){
            const auto units=e.value120X ? e.value120X : ((e.modifiers & ui::ShiftModifier)?e.value120Y:0);
            dx=units?units*0.65:dx*4;
        }
        if(dx==0)return m_panHorizontal;
        m_shift=std::clamp(m_shift-dx,0.,std::max(0.,track->total-track->geometry().width));
        requestLayout();return true;
    };
    if(m_view)m_view->columnScroll=pan;
    for(auto& pane:m_chain)pane.view->columnScroll=pan;
    m_parentView=m_chain.empty()?nullptr:m_chain.back().view;
    requestLayout();
}
void FolderPage::refreshExtras()
{
    if (!m_summary) return;
    const bool gallery = m_viewMethod == Preferences::Gallery;
    m_summary->refresh(isVisible() && !m_arrangement && (gallery || Preferences::instance().showPreview()), gallery);
}

void FolderPage::setHeaderHeight(double height)
{
    if (m_headerHeight == height)
        return;
    m_headerHeight = height;
    requestLayout();
}

void FolderPage::layout()
{
    const ui::RectF rect = localRect();
    if (m_view) {
        const bool gallery = m_viewMethod == Preferences::Gallery && !m_arrangement;
        const bool preview = !gallery && !m_arrangement && Preferences::instance().showPreview() && rect.width >= 460;
        const bool columns = m_parentView && m_viewMethod == Preferences::Columns && rect.width >= 330;
        const double right = preview ? std::clamp(rect.width * .32, 180., 280.) : 0;
        const double available=std::max(0.,rect.height-m_headerHeight);
        const double galleryHeight=gallery?std::clamp(available*m_galleryFraction,
            std::min(180.,available*.55),std::max(available*.55,available-104.)):0;
        double total=0;
        if(columns) for(auto& e:m_chain)total+=e.width;
        const double viewport=std::max(0.,rect.width-right);
        const double overflow=columns?std::max(0.,total+std::min(360.,viewport*.65)-viewport):0.;
        m_shift=std::clamp(m_shift,0.,overflow);
        double left=m_shift-overflow;
        auto* track=static_cast<ColumnTrack*>(m_track);
        track->setVisible(overflow>0);
        if(overflow>0){
            track->total=viewport+overflow;track->offset=-left;
            track->setGeometry({0,rect.height-11,viewport,11});
            track->requestPaint();
        }
        for(auto& e:m_chain){
            e.view->setVisible(columns && left+e.width>0 && left<viewport);
            e.divider->setVisible(columns && left+e.width>0 && left+e.width<viewport);
            if(!columns)continue;
            e.view->setGeometry({left,0,e.width,std::max(0.,rect.height-(overflow>0?11.:0.))});
            e.view->setTopInset(m_headerHeight+kSmallSpacing);
            left+=e.width;
            e.divider->setSidebarWidth(e.width);
            e.divider->setGeometry({left-4,m_headerHeight,9,std::max(0.,available-11)});
        }
        m_summary->setActive((gallery || preview) && isVisible(), gallery);
        m_summary->setGeometry(gallery ? ui::RectF{0,m_headerHeight,rect.width,galleryHeight}
                                      : ui::RectF{rect.width-right,m_headerHeight,right,std::max(0.,rect.height-m_headerHeight)});
        const ui::RectF viewRect {left, gallery ? m_headerHeight + galleryHeight : 0,
                                 std::max(0., rect.width-left-right),
                                 std::max(0., rect.height - (gallery ? m_headerHeight + galleryHeight : 0))};
        m_view->setGeometry(viewRect);
        m_galleryDivider->setVisible(gallery);
        if (gallery) {
            m_galleryDivider->setGeometry({0,m_headerHeight+galleryHeight-4,rect.width,9});
            raiseChild(m_galleryDivider);
        }
        if (gallery)
            m_view->setTopInset(0);
        else if (m_viewMethod != Preferences::Grid)
            m_view->setTopInset(m_headerHeight + kSmallSpacing);
        else
            m_view->setTopInset(m_headerHeight);
        m_backdrop->setBaseColor(ui::Theme::current().secondBackground);
        m_backdrop->setVisible(m_view->topInset() > 0);
        m_backdrop->setGeometry({0, 0, viewRect.width, m_view->headerHeight()});
        const bool searching = !m_model->searchText().empty();
        m_pathStrip->setVisible(searching);
        m_pathStrip->setGeometry({left, rect.height - 28, viewRect.width, 28});
        m_view->setBottomInset(searching ? 28 : (overflow>0?11:0));
    }

    const FolderModel& model = *m_model;
    m_noResults->setVisible(!model.searchText().empty() && model.status() == FolderModel::Status::Ready
                            && model.count() == 0 && !model.searchBusy());
    const ui::SizeF size = m_noResults->sizeHint();
    m_noResults->setGeometry({ui::rounding::centeredStart(rect.width, size.width),
                              ui::rounding::centeredStart(rect.height, size.height), size.width, size.height});
}

void FolderPage::paint(ui::Painter& painter)
{
    painter.fillRect(localRect(), ui::Theme::current().secondBackground);
}

void FolderPage::openUrl(const std::string& url)
{
    m_model->setUrl(url);
    focusView();
}

void FolderPage::focusView()
{
    if (isVisible() && m_view && m_view->contentView())
        m_view->contentView()->setFocus();
}

void FolderPage::goBack()
{
    m_model->goBack();
}

void FolderPage::goForward()
{
    m_model->goForward();
}

// Rows arrive in batches: the saved offset is applied as soon as it is in
// reach, so the folder does not first show its top, and the nearest one
// once the listing is complete.
void FolderPage::restoreViewPosition(bool complete)
{
    if (std::isnan(m_pendingViewPosition) || !m_view)
        return;

    m_view->forceLayout();
    const double maximum = m_view->maximumContentY();
    if (!complete && m_pendingViewPosition > maximum)
        return;
    m_view->setContentY(std::clamp(m_pendingViewPosition, 0.0, maximum));
    m_pendingViewPosition = NAN;
}

// The view's keys before the view itself.
bool FolderPage::handleKey(const ui::KeyEvent& event)
{
    if (m_preview->filterKey(event))
        return true;

    FolderModel& model = *m_model;
    const uint32_t modifiers = event.modifiers;
    const uint32_t key = event.key;
    const bool control = modifiers & ui::ControlModifier;
    const bool typing=(modifiers==ui::NoModifier || modifiers==ui::ShiftModifier)
        && !event.text.empty() && static_cast<unsigned char>(event.text.front())>=33
        && event.text.front()!=127 && key!=ui::key::Space;
    if(!typing)model.resetPrefix();
    if (modifiers == ui::NoModifier && m_viewMethod == Preferences::Gallery
        && (key == ui::key::Left || key == ui::key::Right)) {
        m_summary->browse(key == ui::key::Left ? -1 : 1);
        return true;
    }
    if (modifiers == ui::NoModifier && m_viewMethod == Preferences::Columns) {
        if (key == ui::key::Left) { model.up(); return true; }
        if (key == ui::key::Right) {
            const auto rows = model.selectedRows();
            if (rows.size() == 1 && model.item(rows.front())->isDir)
                model.openSelected();
            return true;
        }
    }

    if (key == ui::key::Space && modifiers == ui::NoModifier) {
        if (!event.repeat)
            m_preview->toggle();
        return true;
    }

    if (modifiers == (ui::ControlModifier | ui::ShiftModifier) && (key == 'n' || key == 'N')) {
        if (!event.repeat)
            model.newFolder();
        return true;
    }
    if (modifiers == ui::ControlModifier && key == 'o') {
        if (!event.repeat)
            model.openSelected();
        return true;
    }

    if (ui::commandKeys()) {
        // Command reaches us as Ctrl; outside text fields these go to the file view.
        if (modifiers == ui::NoModifier && (key == ui::key::Return || key == ui::key::KeypadEnter)) {
            if (!event.repeat)
                model.openSelected();
            return true;
        }
        if (modifiers == ui::ControlModifier) {
            switch (key) {
            case ui::key::BackSpace:
                model.keyDeletePress();
                return true;
            case ui::key::Up:
                model.up();
                return true;
            case ui::key::Down:
                model.openSelected();
                return true;
            case '[':
                model.goBack();
                return true;
            case ']':
                model.goForward();
                return true;
            case 'i':
                model.openPropertiesDialog();
                return true;
            default:
                break;
            }
        }
        // Command+Shift+.; Shift makes the key ">" on most layouts.
        if (modifiers == (ui::ControlModifier | ui::ShiftModifier) && (key == '.' || key == '>')) {
            model.setShowHiddenFiles(!model.showHiddenFiles());
            return true;
        }
    }

    // Alt+Up, Alt+Left, Alt+Right and Alt+Enter, as in other file managers.
    if (modifiers == ui::AltModifier) {
        switch (key) {
        case ui::key::Up:
            model.up();
            return true;
        case ui::key::Left:
            model.goBack();
            return true;
        case ui::key::Right:
            model.goForward();
            return true;
        case ui::key::Return:
        case ui::key::KeypadEnter:
            model.openPropertiesDialog();
            return true;
        default:
            break;
        }
    }

    if (key == ui::key::Return || key == ui::key::KeypadEnter) {
        model.openSelected();
    } else if (key == 'c' && control) {
        model.copy();
    } else if (key == 'x' && control) {
        model.cut();
    } else if (key == 'w' && control) {
        if (onCloseRequested)
            onCloseRequested();
    } else if (key == 'v' && control) {
        model.paste();
    } else if (key == style::key::F2) {
        model.requestRename.emit();
    } else if (key == 'l' && control) {
        if (onRequestPathEditor)
            onRequestPathEditor();
    } else if (key == 'a' && control) {
        model.selectAll();
    } else if (key == ui::key::BackSpace) {
        model.up();
    } else if (key == ui::key::Delete) {
        if (modifiers == ui::ShiftModifier && !model.isTrash() && model.action("trash").enabled)
            model.openDeleteDialog();
        else
            model.keyDeletePress();
    } else if (key == style::key::F5) {
        model.refresh();
    } else if (key == 'h' && control) {
        model.setShowHiddenFiles(!model.showHiddenFiles());
    } else if (key == 'z' && control) {
        if (modifiers & ui::ShiftModifier)
            model.redo();
        else
            model.undo();
    } else {
        if (typing) {
            model.keyboardSearch(event.text);
            return true;
        }
        // The event still reaches the view.
        return false;
    }
    // Taken here, before the view sees the key.
    return true;
}

} // namespace fm
