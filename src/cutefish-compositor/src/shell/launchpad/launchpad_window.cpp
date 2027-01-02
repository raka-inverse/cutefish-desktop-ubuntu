// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/launchpad/launchpad_window.h"

#include <algorithm>
#include <cmath>

#include "core/main_loop.h"
#include "input/seat.h"
#include <chrono>
#include "shell/dock/dock.h"
#include "shell/launchpad/launchpad.h"
#include "shell/launchpad/launchpad_view.h"
#include "shell/launchpad/launchpad_wallpaper.h"
#include "shell/shell_window.h"
#include "ui/embedded_window.h"
#include "wm/window.h"
#include "wm/window_manager.h"

#include "shell/launchpad/native_search.h"
namespace cutefish::shell {

LaunchpadWindow::LaunchpadWindow(Shell *shell, std::unique_ptr<Launchpad> launchpad, Dock *dock,
                                 Wallpaper *wallpaper)
    : m_shell(shell)
    , m_launchpad(std::move(launchpad))
    , m_dock(dock)
    , m_wallpaper(std::make_unique<LaunchpadWallpaper>(wallpaper))
{
    m_window = std::make_unique<ShellWindow>(shell, wm::WindowRole::Launchpad);
    auto view = std::make_unique<LaunchpadView>(*m_launchpad, *m_wallpaper, shell->badges());
    m_view = view.get();
    m_window->setContentView(std::move(view));
    m_window->window()->setBackgroundColor(ui::Color {0, 0, 0, 0});
    m_window->window()->onActiveChanged = [this] { activeChanged(); };
    m_window->onCloseRequested = [this] { m_launchpad->hide(); };

    m_launchpad->showWindow = [this] { showWindow(); };
    m_launchpad->hideWindow = [this] { hideWindow(); };
    LaunchpadModel &model = m_launchpad->applications();
    m_searchPanel=std::make_unique<ShellWindow>(shell,wm::WindowRole::Picker);
    auto panel=std::make_unique<NativeSearch>(model);
    auto *search=panel.get();
    m_searchPanel->setContentView(std::move(panel));
    m_searchPanel->window()->setBackgroundColor(ui::Color{0,0,0,0});
    auto screen=std::make_shared<std::string>();
    search->fit=[this,screen](int rows){
        auto *output=m_shell->output(*screen);
        if(!output)return;
        auto area=m_shell->workArea(*output);
        int w=std::min(636,std::max(220,area.width()-30));
        int h=rows?76+rows*46:65;
        m_searchPanel->setGeometry(base::Rect(area.x()+(area.width()-w)/2,
              area.y()+std::max(0,std::min(area.height()/5,area.height()-h)),w,h));
        auto glass=ui::Theme::current().darkMode?popupGlass(.10,.11,.14,.42):popupGlass(.96,.97,1,.50);
        glass.blurSigma=12;
        m_searchPanel->setBackgroundBlur(base::Rect(0,0,w,h),23,glass);
    };
    search->dismiss=[this,search]{
        if(!m_searchPanel->isShown())return;
        search->stop();
        m_searchPanel->hide();
    };
    m_searchPanel->onCloseRequested=search->dismiss;
    auto lost=std::make_shared<std::chrono::steady_clock::time_point>();
    m_searchPanel->onKeyboardFocusChanged=[this,search,lost](bool focused){
        if(!focused && m_searchPanel->isShown()){
            *lost=std::chrono::steady_clock::now();
            search->dismiss();
        }
    };
    m_launchpad->toggleSearch=[this,search,screen,lost](bool fromBar){
        if(fromBar && std::chrono::steady_clock::now() - *lost < std::chrono::milliseconds(140))return;
        if(m_searchPanel->isShown()){search->dismiss();return;}
        if(m_launchpad->isShown())m_launchpad->hide();
        screen->clear();
        if(auto* seat=m_shell->seat()){
            const auto location=seat->pointerLocation();
            if(auto *o=m_shell->outputAt(base::Point(int(location.x()),int(location.y()))))*screen=o->name;
        }
        m_searchPanel->setOutput(*screen);
        search->reset();m_searchPanel->show();
    };
    m_subscriptions.push_back(m_shell->outputsChanged.connect([search]{search->dismiss();}));
    model.clearNewInstalled(m_launchpad->takeOpenedApplications());
    m_subscriptions.push_back(model.applicationLaunched.connect([this] { m_launchpad->hide(); }));
    m_subscriptions.push_back(m_view->dismissRequested.connect([this] { m_launchpad->hide(); }));
    m_subscriptions.push_back(m_shell->outputsChanged.connect([this] { updateGeometry(); }));
    if (m_dock)
        m_subscriptions.push_back(m_dock->primaryGeometryChanged.connect([this] { updateGeometry(); }));

    updateGeometry();
}

LaunchpadWindow::~LaunchpadWindow()
{
    *m_alive = false;
    m_subscriptions.clear();
    m_launchpad->showWindow = nullptr;
    m_launchpad->hideWindow = nullptr;
    m_launchpad->toggleSearch=nullptr;
    m_searchPanel->onKeyboardFocusChanged=nullptr;
    m_searchPanel.reset();
    m_window.reset();
    m_wallpaper.reset();
    m_launchpad.reset();
}

void LaunchpadWindow::updateGeometry()
{
    const Shell::Output *output = m_shell->output({});
    if (!output)
        return;
    m_window->setOutput(output->name);
    m_window->setGeometry(output->bounds);
    m_wallpaper->setSurfaceSize(output->pixelSize);

    LaunchpadMetrics::Margins margins;
    const base::Rect dock = m_dock && m_dock->primaryGeometry ? m_dock->primaryGeometry() : base::Rect();
    if (!dock.isEmpty()) {
        switch (m_dock->settings().direction()) {
        case DockSettings::Left:
            margins.left = dock.width();
            break;
        case DockSettings::Right:
            margins.right = dock.width();
            break;
        case DockSettings::Bottom:
            margins.bottom = dock.height();
            break;
        }
    }
    m_view->setMargins(margins);
    m_view->preloadIcons();

    base::Rect available = m_shell->workArea(*output);
    available.translate(-output->bounds.x(), -output->bounds.y());
    m_view->setAvailableGeometry(ui::RectF {double(available.x()), double(available.y()),
                                            double(available.width()), double(available.height())});
}

void LaunchpadWindow::showWindow()
{
    updateGeometry();
    m_view->setShown(true);
    m_window->show();
    m_window->activate();
}

void LaunchpadWindow::hideWindow()
{
    m_view->setShown(false);
    m_window->hide();
    m_shell->releaseFreedMemorySoon();
}

bool LaunchpadWindow::keepsShownWhileInactive() const
{
    if (m_launchpad->isDragging() || m_view->isMenuOpen())
        return true;
    const auto &windows = m_shell->windowManager()->windows();
    return std::any_of(windows.begin(), windows.end(), [](const wm::Window *window) {
        return window->role() == wm::WindowRole::Capture && window->isVisible();
    });
}

void LaunchpadWindow::activeChanged()
{
    ui::Window *window = m_window->window();
    if (!window || window->isActive() || !m_launchpad->isShown() || keepsShownWhileInactive())
        return;
    // A turn later: activation can pass through other windows on its way to
    // one of the launchpad's own.
    std::weak_ptr<bool> alive = m_alive;
    core::mainLoop()->post([this, alive] {
        if (alive.expired())
            return;
        ui::Window *window = m_window->window();
        if (!window || window->isActive() || !m_launchpad->isShown() || keepsShownWhileInactive())
            return;
        m_launchpad->deactivated();
    });
}

} // namespace cutefish::shell
