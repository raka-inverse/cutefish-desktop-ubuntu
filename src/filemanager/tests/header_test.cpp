// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "testutil.h"

#include "core/preferences.h"
#include "model/foldermodel.h"
#include "views/folderpage.h"
#include "views/folderview.h"
#include "views/folderwindow.h"
#include "views/renameeditor.h"

#include "base/url.h"
#include "ui/application.h"
#include "ui/header_button.h"
#include "ui/label.h"
#include "ui/menu.h"
#include "ui/test_input.h"
#include "ui/text_area.h"
#include "ui/window.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <memory>

using namespace cutefish;
using fmtest::runUntil;

extern ui::Application* s_app;

namespace {

class WindowHost : public fm::FileManagerHost
{
public:
    fm::FolderWindow* openFolderWindow(const fm::FolderPage::Start&, ui::Window*) override { return nullptr; }
    void openFolders(const std::vector<std::string>&) override {}
    void showProperties(const fm::FileItemList&, ui::Window*) override {}
    void showOpenWith(const std::string&, ui::Window*) override {}
    void confirmDelete(const std::vector<std::string>&, ui::Window*) override {}
    void confirmEmptyTrash(ui::Window*) override {}
    void confirmLaunch(const std::string&, ui::Window*) override {}
    void windowClosed(fm::FolderWindow*) override {}
};

} // namespace

static ui::View* findView(ui::View* view, const std::string& name)
{
    if (view->name() == name)
        return view;
    for (const auto& child : view->children()) {
        if (ui::View* found = findView(child.get(), name))
            return found;
    }
    return nullptr;
}

static void dragBy(ui::Window& window, ui::PointF from, ui::PointF delta)
{
    const ui::PointF to = {from.x + delta.x, from.y + delta.y};
    ui::TestInput::movePointer(window, from);
    ui::TestInput::press(window, from);
    ui::TestInput::movePointer(window, to);
    ui::TestInput::release(window, to);
}

TEST(HeaderTest, ViewModeButtonsSwitchAndFollowPreferences)
{
    fmtest::TemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    auto& preferences = fm::Preferences::instance();
    preferences.setViewMethod(fm::Preferences::Grid);

    WindowHost host;
    fm::FolderPage::Start start;
    start.url = base::url::fromLocalFile(directory.path());
    fm::FolderWindow folderWindow(&host, start, {600, 500});
    ui::Window& window = folderWindow.window();
    folderWindow.show();
    window.grab();

    auto* icons = dynamic_cast<ui::HeaderButton*>(findView(window.contentView(), "iconsButton"));
    auto* list = dynamic_cast<ui::HeaderButton*>(findView(window.contentView(), "listButton"));
    auto* search = findView(window.contentView(), "searchButton");
    auto* back = findView(window.contentView(), "backButton");
    ASSERT_TRUE(icons && list && search && back);
    const auto center = [](ui::View* view) {
        return view->mapToWindow({view->geometry().width / 2, view->geometry().height / 2});
    };
    for (double scale : {1.0, 1.75, 2.0}) {
        window.setScale(scale);
        window.grab();
        EXPECT_GT(icons->geometry().width, back->geometry().width);
        EXPECT_EQ(list->geometry().width, icons->geometry().width);
        EXPECT_EQ(icons->geometry().height, back->geometry().height);
        EXPECT_EQ(center(icons).y, center(back).y);
        EXPECT_EQ(center(list).y, center(search).y);
        EXPECT_EQ(center(list).x - center(icons).x, icons->geometry().width);
        auto* group = icons->parent();
        EXPECT_EQ(center(group).x, (center(icons).x + center(list).x) / 2);
        const double gap = search->mapToWindow({}).x - group->mapToWindow({group->geometry().width, 0}).x;
        EXPECT_DOUBLE_EQ(gap, 6);
    }

    EXPECT_TRUE(icons->isChecked());
    ui::TestInput::click(window, center(list));
    EXPECT_EQ(preferences.viewMethod(), fm::Preferences::List);
    EXPECT_EQ(folderWindow.currentPage()->view()->name(), "FolderListView");
    EXPECT_TRUE(list->isChecked());
    EXPECT_FALSE(icons->isChecked());

    ui::TestInput::click(window, center(icons));
    EXPECT_EQ(preferences.viewMethod(), fm::Preferences::Grid);
    EXPECT_EQ(folderWindow.currentPage()->view()->name(), "FolderGridView");
    EXPECT_TRUE(icons->isChecked());
    EXPECT_FALSE(list->isChecked());

    preferences.setViewMethod(fm::Preferences::List);
    EXPECT_TRUE(list->isChecked());
    EXPECT_FALSE(icons->isChecked());
    preferences.setViewMethod(fm::Preferences::Grid);
}

TEST(HeaderTest, FooterPreferencesPersistIndependently)
{
    fmtest::TemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const std::string config = directory.filePath("preferences.conf");
    {
        fm::Preferences preferences(config);
        EXPECT_FALSE(preferences.showStatusBar());
        EXPECT_FALSE(preferences.showPathBar());
        preferences.setShowStatusBar(true);
    }
    {
        fm::Preferences preferences(config);
        EXPECT_TRUE(preferences.showStatusBar());
        EXPECT_FALSE(preferences.showPathBar());
        preferences.setShowPathBar(true);
        preferences.setShowStatusBar(false);
    }
    fm::Preferences preferences(config);
    EXPECT_FALSE(preferences.showStatusBar());
    EXPECT_TRUE(preferences.showPathBar());
}

TEST(HeaderTest, OptionalFooterTracksTheActiveFolderAndSelection)
{
    auto& preferences = fm::Preferences::instance();
    const bool oldPath = preferences.showPathBar();
    const bool oldStatus = preferences.showStatusBar();
    const bool oldCapacity = preferences.showFreeSpace();
    struct Restore {
        bool path;
        bool status;
        bool capacity;
        ~Restore() {
            fm::Preferences::instance().setShowPathBar(path);
            fm::Preferences::instance().setShowStatusBar(status);
            fm::Preferences::instance().setShowFreeSpace(capacity);
        }
    } restore {oldPath, oldStatus, oldCapacity};
    preferences.setShowFreeSpace(false);
    preferences.setShowPathBar(false);
    preferences.setShowStatusBar(false);
    fmtest::TemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    ASSERT_TRUE(fmtest::writeFile(directory.filePath("alpha.txt")));
    ASSERT_TRUE(fmtest::writeFile(directory.filePath("beta.txt")));
    ASSERT_TRUE(std::filesystem::create_directory(directory.filePath("Nested")));
    WindowHost host;
    fm::FolderPage::Start start;
    start.url = base::url::fromLocalFile(directory.path());
    fm::FolderWindow folderWindow(&host, start, {600, 500});
    auto& window = folderWindow.window();
    folderWindow.show();
    auto& model = folderWindow.currentPage()->model();
    ASSERT_TRUE(runUntil(s_app->loop(), [&] { return model.status() == fm::FolderModel::Status::Ready
                                                   && model.count() == 3; }));

    auto* footer = findView(window.contentView(), "folderFooter");
    auto* path = findView(window.contentView(), "bottomPathBar");
    auto* status = dynamic_cast<ui::Label*>(findView(window.contentView(), "statusBar"));
    auto* pages = findView(window.contentView(), "pages");
    ASSERT_TRUE(footer && path && status && pages);
    window.grab();
    const double fullHeight = pages->geometry().height;
    EXPECT_FALSE(footer->isVisible());

    preferences.setShowStatusBar(true);
    window.grab();
    EXPECT_TRUE(status->isVisible());
    EXPECT_FALSE(path->isVisible());
    EXPECT_EQ(status->text(), "3 items");
    EXPECT_LT(pages->geometry().height, fullHeight);
    model.setSelected(0);
    EXPECT_EQ(status->text(), "1 of 3 selected");

    preferences.setShowPathBar(true);
    window.grab();
    EXPECT_TRUE(path->isVisible());
    EXPECT_TRUE(status->isVisible());
    EXPECT_DOUBLE_EQ(pages->geometry().height + footer->geometry().height, fullHeight);

    folderWindow.openTab(base::url::fromLocalFile(directory.filePath("Nested")));
    ASSERT_TRUE(runUntil(s_app->loop(), [&] {
        return folderWindow.currentPage()->model().status() == fm::FolderModel::Status::Ready;
    }));
    EXPECT_EQ(status->text(), "0 items");
    folderWindow.setCurrentTab(0);
    EXPECT_EQ(status->text(), "1 of 3 selected");

    preferences.setShowPathBar(false);
    preferences.setShowStatusBar(false);
    window.grab();
    EXPECT_FALSE(footer->isVisible());
    EXPECT_DOUBLE_EQ(pages->geometry().height, fullHeight);
}

// A maximized window still moves from the path bar, as from the rest of the
// header; a click there still opens the editor.
TEST(HeaderTest, PathBarDragsMoveTheWindow)
{
    base::EventLoop& loop = s_app->loop();
    fmtest::TemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    std::filesystem::create_directories(directory.filePath("a/b"));
    const std::string url = base::url::fromLocalFile(directory.filePath("a/b"));

    WindowHost host;
    fm::FolderPage::Start start;
    start.url = url;
    fm::FolderWindow folderWindow(&host, start);
    ui::Window& window = folderWindow.window();
    folderWindow.show();
    fm::FolderModel& model = folderWindow.currentPage()->model();
    ASSERT_TRUE(runUntil(loop, [&] { return model.status() == fm::FolderModel::Status::Ready; }));
    window.setMaximized(true);
    window.grab();
    ASSERT_TRUE(window.states().maximized);

    ui::View* pathBar = findView(window.contentView(), "pathBar");
    ui::View* editor = findView(window.contentView(), "pathEditor");
    ASSERT_NE(pathBar, nullptr);
    ASSERT_NE(editor, nullptr);
    const double middle = pathBar->geometry().height / 2;
    const ui::PointF empty = pathBar->mapToWindow({pathBar->geometry().width - 10, middle});
    const ui::PointF crumb = pathBar->mapToWindow({20, middle});

    dragBy(window, empty, {0, 20});
    EXPECT_EQ(ui::TestInput::moveRequests(window), 1);
    window.grab();
    EXPECT_FALSE(editor->isVisible());

    dragBy(window, crumb, {30, 0});
    EXPECT_EQ(ui::TestInput::moveRequests(window), 2);
    fmtest::runFor(loop, 100);
    EXPECT_EQ(folderWindow.currentPage()->currentUrl(), directory.filePath("a/b"));

    ui::TestInput::click(window, empty);
    window.grab();
    EXPECT_TRUE(editor->isVisible());
    EXPECT_EQ(ui::TestInput::moveRequests(window), 2);
}

// A window can go in the turn its tabs changed: what the tab bar left for the
// next turn must not reach it.
TEST(HeaderTest, WindowGoesRightAfterItsTabsChange)
{
    base::EventLoop& loop = s_app->loop();
    fmtest::TemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const std::string url = base::url::fromLocalFile(directory.path());

    WindowHost host;
    fm::FolderPage::Start start;
    start.url = url;
    auto folderWindow = std::make_unique<fm::FolderWindow>(&host, start);
    folderWindow->show();
    fmtest::runFor(loop, 50);

    folderWindow->openTab(url);
    EXPECT_EQ(folderWindow->tabCount(), 2);
    folderWindow.reset();
    fmtest::runFor(loop, 50);
}

TEST(HeaderTest, WindowShowsItsMenusInTheMenuBar)
{
    base::EventLoop& loop = s_app->loop();
    fmtest::TemporaryDir directory;
    ASSERT_TRUE(directory.isValid());

    WindowHost host;
    fm::FolderPage::Start start;
    start.url = base::url::fromLocalFile(directory.path());
    auto folderWindow = std::make_unique<fm::FolderWindow>(&host, start);
    folderWindow->show();
    fmtest::runFor(loop, 50);

    ui::Menu* menu = folderWindow->window().mainMenu();
    ASSERT_TRUE(menu);
    const std::vector<ui::MenuRole> roles {ui::MenuRole::Application, ui::MenuRole::None, ui::MenuRole::None,
                                           ui::MenuRole::None, ui::MenuRole::None, ui::MenuRole::Windows};
    for (size_t i = 0; i < roles.size(); ++i) {
        ASSERT_TRUE(menu->submenu(i)) << i;
        EXPECT_EQ(menu->submenu(i)->role(), roles[i]) << i;
    }
    EXPECT_FALSE(menu->submenu(roles.size()));
    EXPECT_FALSE(findView(folderWindow->window().contentView(), "optionsButton"));

    // Opening a menu fills its rows from the folder's actions.
    ui::Menu* file = menu->submenu(1);
    ASSERT_TRUE(file->onAboutToShow);
    file->onAboutToShow();
    folderWindow.reset();
    fmtest::runFor(loop, 50);
}

// A new session language takes the text again where the user was: the tabs,
// the folder and its history, the selection and an open rename with its text.
TEST(HeaderTest, LanguageChangeKeepsWhereTheUserWas)
{
    base::EventLoop& loop = s_app->loop();
    fmtest::TemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    std::filesystem::create_directories(directory.filePath("a"));
    ASSERT_TRUE(fmtest::writeFile(directory.filePath("a/notes.txt")));
    ASSERT_TRUE(fmtest::writeFile(directory.filePath("a/other.txt")));
    const std::string other = base::url::fromLocalFile(directory.filePath("a/other.txt"));

    WindowHost host;
    fm::FolderPage::Start start;
    start.url = base::url::fromLocalFile(directory.path());
    fm::FolderWindow folderWindow(&host, start);
    ui::Window& window = folderWindow.window();
    folderWindow.show();
    folderWindow.openTab(start.url);
    folderWindow.setCurrentTab(0);
    fm::FolderPage* page = folderWindow.currentPage();
    fm::FolderModel& model = page->model();
    page->openUrl(directory.filePath("a"));
    ASSERT_TRUE(runUntil(loop, [&] { return model.status() == fm::FolderModel::Status::Ready && model.count() == 2; }));
    window.grab();
    const int row = model.rowForUrl(other);
    ASSERT_GE(row, 0);
    fm::FolderView* view = page->view();
    view->setCurrentIndex(row);
    model.setSelected(row);
    window.grab();
    view->rename();
    ASSERT_TRUE(view->isRenaming());
    auto* editor = static_cast<fm::RenameEditor*>(findView(view, "renameEditor"));
    ASSERT_NE(editor, nullptr);
    auto* field = static_cast<ui::TextArea*>(editor->children().front().get());
    field->setText("draft.txt");

    ui::Application::instance()->languageChanged.emit();
    fmtest::runFor(loop, 100);
    ASSERT_TRUE(runUntil(loop, [&] { return model.status() == fm::FolderModel::Status::Ready; }));
    window.grab();

    EXPECT_EQ(folderWindow.tabCount(), 2);
    EXPECT_EQ(folderWindow.currentTab(), 0);
    EXPECT_EQ(folderWindow.currentPage(), page);
    EXPECT_EQ(page->currentUrl(), directory.filePath("a"));
    EXPECT_TRUE(model.canGoBack());
    EXPECT_EQ(model.count(), 2);
    EXPECT_EQ(model.selectedUrls(), std::vector<std::string> {other});
    EXPECT_EQ(page->view(), view);
    EXPECT_TRUE(view->isRenaming());
    EXPECT_EQ(findView(view, "renameEditor"), editor);
    EXPECT_EQ(field->text(), "draft.txt");
}

TEST(HeaderTest, AdvancedPreferencesPersistAndFolderOverridesAreIndependent)
{
    fmtest::TemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const auto config = directory.filePath("advanced.conf");
    const std::string a = directory.filePath("A"), b = directory.filePath("B");
    {
        fm::Preferences p(config);
        auto options=p.optionsFor(a);
        options.mode=fm::Preferences::Columns;
        options.iconSize=96;
        options.columns=2;
        options.sort=fm::Preferences::Size;
        p.setFolderOptions(a,options);
        p.setViewMethod(fm::Preferences::Gallery);
        p.setShowSidebar(false);
        p.setToolbarActions(fm::Preferences::NewFolder | fm::Preferences::Info);
        p.setSidebarSections(fm::Preferences::Internal);
        p.setShowFreeSpace(false);
        p.setNewWindowLocation("~");
        p.setShowExtensions(false);
        p.setWarnExtension(false);
        p.setAlternateOpenInTab(false);
        EXPECT_EQ(p.optionsFor(a).mode,fm::Preferences::Columns);
        EXPECT_EQ(p.optionsFor(b).mode,fm::Preferences::Gallery);
    }
    fm::Preferences p(config);
    EXPECT_EQ(p.optionsFor(a).mode,fm::Preferences::Columns);
    EXPECT_EQ(p.optionsFor(a).iconSize,96);
    EXPECT_EQ(p.optionsFor(a).columns,2);
    EXPECT_EQ(p.optionsFor(a).sort,fm::Preferences::Size);
    EXPECT_EQ(p.optionsFor(b).mode,fm::Preferences::Gallery);
    EXPECT_FALSE(p.showSidebar());
    EXPECT_FALSE(p.showFreeSpace());
    EXPECT_FALSE(p.showExtensions());
    EXPECT_FALSE(p.warnExtension());
    EXPECT_FALSE(p.alternateOpenInTab());
    EXPECT_EQ(p.newWindowLocation(),"~");
    EXPECT_EQ(p.toolbarActions(),fm::Preferences::NewFolder | fm::Preferences::Info);
    EXPECT_EQ(p.sidebarSections(),fm::Preferences::Internal);
    p.clearFolderOptions(a);
    EXPECT_FALSE(p.hasFolderOptions(a));
    EXPECT_EQ(p.optionsFor(a).mode,fm::Preferences::Gallery);
}

TEST(HeaderTest, BrowserExtraModesReuseTheCurrentFolder)
{
    auto& p=fm::Preferences::instance();
    const int previous=p.viewMethod();
    struct Restore {int mode; ~Restore(){fm::Preferences::instance().setViewMethod(mode);}} restore{previous};
    p.setViewMethod(fm::Preferences::Grid);
    fmtest::TemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    ASSERT_TRUE(fmtest::writeFile(directory.filePath("sample.txt")));
    WindowHost host;
    fm::FolderPage::Start start;
    start.url=base::url::fromLocalFile(directory.path());
    fm::FolderWindow folder(&host,start,{900,620});
    folder.show();
    ASSERT_TRUE(runUntil(s_app->loop(),[&]{return folder.currentPage()->model().status()==fm::FolderModel::Status::Ready;}));
    auto* page=folder.currentPage();
    page->setViewMethod(fm::Preferences::Columns);
    folder.window().grab();
    EXPECT_EQ(page->viewMethod(),fm::Preferences::Columns);
    EXPECT_NE(findView(folder.window().contentView(),"columnParent"),nullptr);
    EXPECT_EQ(page->model().count(),1);
    page->setViewMethod(fm::Preferences::Gallery);
    folder.window().grab();
    EXPECT_EQ(page->viewMethod(),fm::Preferences::Gallery);
    auto* summary=findView(folder.window().contentView(),"fileSummary");
    ASSERT_NE(summary,nullptr);
    EXPECT_TRUE(summary->isVisible());
    EXPECT_EQ(page->model().count(),1);
    page->setViewMethod(fm::Preferences::Grid);
    folder.window().grab();
    EXPECT_EQ(page->viewMethod(),fm::Preferences::Grid);
}
