// SPDX-License-Identifier: BSD-3-Clause
#include "views/browseroptions.h"
#include "core/preferences.h"
#include "base/i18n.h"
#include "base/paths.h"
#include "ui/combo_box.h"
#include "ui/dialog_window.h"
#include "ui/label.h"
#include "ui/keys.h"
#include "ui/painter.h"
#include "ui/switch.h"
#include "ui/text_field.h"
#include "ui/theme.h"
#include "ui/window.h"
#include <algorithm>
#include <functional>
#include <vector>

using cutefish::i18n::tr;
namespace fm {
namespace {
class OptionsContent : public ui::View
{
public:
    OptionsContent(OptionsPage page, std::string url, std::function<void()> close)
        : m_url(std::move(url))
    {
        setName("browserOptions");
        auto& prefs = Preferences::instance();
        m_title = addChild<ui::Label>(page == OptionsPage::Settings ? tr("File Manager Settings")
                    : page == OptionsPage::View ? tr("Folder View Options") : tr("Toolbar Actions"));
        m_title->setWeight(700);
        m_title->setFontSize(20);
        m_done = addChild<ui::DialogButton>(tr("Done"), true);
        m_done->onClicked = std::move(close);
        const std::vector<std::string> modes {tr("List"), tr("Icons"), tr("Columns"), tr("Gallery")};
        if (page == OptionsPage::Settings) {
            m_section = addChild<ui::ComboBox>(std::vector<std::string>{tr("General"), tr("Sidebar"), tr("Advanced")});
            m_section->onActivated = [this](int index) { m_selected = index; requestLayout(); };
            m_section->setCurrentIndex(0);
            text(0, tr("New windows"));
            const std::vector<std::string> locations {"", "~",
                base::paths::userDirectory(base::paths::UserDirectory::Desktop),
                base::paths::userDirectory(base::paths::UserDirectory::Documents),
                base::paths::userDirectory(base::paths::UserDirectory::Downloads), "/"};
            int index = 0;
            for (size_t i=0; i<locations.size(); ++i)
                if (locations[i] == prefs.newWindowLocation()) { index = int(i); break; }
            choice(0, {tr("Current folder"), tr("Home"), tr("Desktop"), tr("Documents"), tr("Downloads"), tr("Computer")},
                   index, [locations](int i) {
                if (i >= 0 && size_t(i) < locations.size()) Preferences::instance().setNewWindowLocation(locations[size_t(i)]);
            });
            text(0, tr("Default view"));
            choice(0, modes, prefs.viewMethod(), [](int i) { Preferences::instance().setViewMethod(i); });
            toggle(0, tr("Ctrl / Command double-click opens folders in tabs"), prefs.alternateOpenInTab(), [](bool b) { Preferences::instance().setAlternateOpenInTab(b); });
            toggle(0, tr("Show status bar"), prefs.showStatusBar(), [](bool b) { Preferences::instance().setShowStatusBar(b); });
            toggle(0, tr("Show path bar"), prefs.showPathBar(), [](bool b) { Preferences::instance().setShowPathBar(b); });
            toggle(0, tr("Show free space in status bar"), prefs.showFreeSpace(), [](bool b) { Preferences::instance().setShowFreeSpace(b); });
            toggle(1, tr("Show sidebar"), prefs.showSidebar(), [](bool b) { Preferences::instance().setShowSidebar(b); });
            for (const auto& [name, mask] : std::vector<std::pair<std::string,int>>{
                    {tr("Internal drives"), Preferences::Internal}, {tr("External devices"), Preferences::Locations},
                    {tr("Network locations"), Preferences::Network}, {tr("Trash"), Preferences::Trash}}) {
                toggle(1, name, prefs.sidebarSections() & mask, [mask](bool b) {
                    auto& p = Preferences::instance();
                    p.setSidebarSections(b ? p.sidebarSections() | mask : p.sidebarSections() & ~mask);
                });
            }
            text(1, tr("Manage individual Favorites by dragging or removing them in the sidebar."));
            toggle(2, tr("Show hidden files"), prefs.showHiddenFiles(), [](bool b) { Preferences::instance().setShowHiddenFiles(b); });
            toggle(2, tr("Keep folders before files"), prefs.foldersFirst(), [](bool b) { Preferences::instance().setFoldersFirst(b); });
            text(2, tr("Search starts in"));
            choice(2, {tr("Current folder"), tr("Home folder")}, prefs.searchHome() ? 1 : 0,
                   [](int i) { Preferences::instance().setSearchHome(i == 1); });
            toggle(2,tr("Show common document and media extensions"),prefs.showExtensions(),[](bool b){Preferences::instance().setShowExtensions(b);});
            toggle(2,tr("Warn before changing a file extension"),prefs.warnExtension(),[](bool b){Preferences::instance().setWarnExtension(b);});
        } else if (page == OptionsPage::View) {
            const auto options = prefs.optionsFor(m_url);
            if (m_url.starts_with('/'))
                toggle(0, tr("Remember options for this folder"), prefs.hasFolderOptions(m_url), [url=m_url](bool b) {
                    auto& p=Preferences::instance();
                    if (b) p.setFolderOptions(url,p.optionsFor(url)); else p.clearFolderOptions(url);
                });
            text(0, tr("View"));
            choice(0, modes, options.mode, [url=m_url](int i) { Preferences::instance().setViewFor(url,i); });
            text(0, tr("Icon size"));
            std::vector<double> sizes{32,48,64,96,128,192,256};
            int closest=0;
            for (int i=1; i<int(sizes.size()); ++i)
                if (std::abs(sizes[i]-options.iconSize)<std::abs(sizes[closest]-options.iconSize)) closest=i;
            choice(0, {"32","48","64","96","128","192","256"}, closest, [url=m_url,sizes](int i) {
                if (i<0 || i>=int(sizes.size())) return;
                auto& p=Preferences::instance(); auto o=p.optionsFor(url); o.iconSize=sizes[i]; p.setOptions(url,o);
            });
            text(0, tr("Sort"));
            choice(0, {tr("Name"), tr("Size"), tr("Date modified"), tr("Kind")}, options.sort,
                   [url=m_url](int i) { auto& p=Preferences::instance(); p.setSortFor(url,i,p.optionsFor(url).descending); });
            toggle(0, tr("Descending"), options.descending, [url=m_url](bool b) {
                auto& p=Preferences::instance(); p.setSortFor(url,p.optionsFor(url).sort,b);
            });
            for (const auto& [name, mask] : std::vector<std::pair<std::string,int>>{
                    {tr("List: Date modified"),1},{tr("List: Size"),2},{tr("List: Kind"),4}}) {
                toggle(0,name,options.columns & mask,[url=m_url,mask](bool b) {
                    auto& p=Preferences::instance(); auto o=p.optionsFor(url);
                    o.columns=b ? o.columns|mask : o.columns&~mask; p.setOptions(url,o);
                });
            }
            button(0,tr("Use current options as defaults"), [url=m_url] {
                auto& p=Preferences::instance(); p.setOptions({},p.optionsFor(url));
            });
        } else {
            text(0,tr("Add shortcuts to the toolbar. Narrow windows use an action menu."));
            for (const auto& [name,mask] : std::vector<std::pair<std::string,int>>{
                    {tr("New Folder"), Preferences::NewFolder},{tr("Get Info"),Preferences::Info},
                    {tr("Open in Terminal"),Preferences::Terminal},{tr("Preview"),Preferences::PreviewAction},
                    {tr("Connect to Server"),Preferences::Connect}}) {
                auto* control=toggle(0,name,prefs.toolbarActions() & mask,[mask](bool b) {
                    auto& p=Preferences::instance(); p.setToolbarActions(b ? p.toolbarActions()|mask : p.toolbarActions()&~mask);
                });
                m_toolbar.push_back(control);
            }
            button(0,tr("Restore default toolbar"),[this] {
                Preferences::instance().setToolbarActions(0);
                for(auto* control:m_toolbar) control->setChecked(false);
            });
        }
    }
protected:
    void layout() override
    {
        const double w=geometry().width;
        m_title->setGeometry({20,16,w-40,30});
        double y=60;
        if (m_section) {
            m_section->setGeometry({20,y,w-40,34});
            y+=46;
        }
        for(const auto& row:m_rows) {
            row.view->setVisible(row.section==m_selected);
            if(row.section!=m_selected) continue;
            row.view->setGeometry({20,y,w-40,row.height});
            y+=row.height+4;
        }
        m_done->setGeometry({w-114,geometry().height-48,94,32});
    }
    void paint(ui::Painter& p) override { p.fillRect(localRect(), ui::Theme::current().secondBackground); }
private:
    struct Row {int section; ui::View* view; double height;};
    ui::Switch* toggle(int section, const std::string& label, bool state, std::function<void(bool)> action) {
        auto* v=addChild<ui::Switch>(label);v->setChecked(state);v->onToggled=std::move(action);
        m_rows.push_back({section,v,32});return v;
    }
    void text(int section,const std::string& label) {
        auto* v=addChild<ui::Label>(label);v->setWrap(true);m_rows.push_back({section,v,36});
    }
    void choice(int section,std::vector<std::string> entries,int selected,std::function<void(int)> action) {
        auto* v=addChild<ui::ComboBox>(std::move(entries));v->setCurrentIndex(selected);v->onActivated=std::move(action);
        m_rows.push_back({section,v,32});
    }
    void button(int section,const std::string& label,std::function<void()> action) {
        auto* v=addChild<ui::DialogButton>(label);v->onClicked=std::move(action);m_rows.push_back({section,v,32});
    }
    std::string m_url;
    int m_selected=0;
    ui::Label* m_title;
    ui::ComboBox* m_section=nullptr;
    ui::DialogButton* m_done;
    std::vector<Row> m_rows;
    std::vector<ui::Switch*> m_toolbar;
};
}
std::unique_ptr<ui::Window> browserOptions(ui::Window* parent, OptionsPage page, const std::string& url,
                                           std::function<void()> close)
{
    auto window=std::make_unique<ui::Window>();
    window->setTransientParent(parent,true);
    window->setTitle(page==OptionsPage::Settings ? tr("File Manager Settings") :
                     page==OptionsPage::View ? tr("View Options") : tr("Customize Toolbar"));
    window->setContentView(std::make_unique<OptionsContent>(page,url,close));
    window->resize({440,page==OptionsPage::View ? 650. : 510.});
    window->setUserResizable(false);
    window->onCloseRequested=close;
    window->addShortcut(ui::NoModifier,ui::key::Escape,std::move(close));
    return window;
}
}
