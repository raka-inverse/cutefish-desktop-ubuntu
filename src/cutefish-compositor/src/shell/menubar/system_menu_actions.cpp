// SPDX-License-Identifier: BSD-3-Clause
#include "shell/menubar/system_menu_actions.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <set>
#include <sstream>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <signal.h>
#include <unistd.h>
#include <utility>

#include "base/event_loop.h"
#include "base/i18n.h"
#include "compositor/surface.h"
#include "core/main_loop.h"
#include "shell/common/app_launcher.h"
#include "shell/common/task_manager.h"
#include "shell/common/task_windows.h"
#include "shell/shell.h"
#include "shell/shell_data.h"
#include "shell/shell_window.h"
#include "ui/dialog_window.h"
#include "ui/embedded_window.h"
#include "ui/keys.h"
#include "ui/label.h"
#include "ui/menu.h"
#include "ui/theme.h"
#include "wm/shell_surface.h"
#include "wm/window.h"
#include "wm/window_manager.h"

using cutefish::i18n::format;
using cutefish::i18n::tr;

namespace cutefish::shell {
namespace {
constexpr size_t kRecentLimit = 10;
constexpr size_t kForceListLimit = 15;

// A reused PID must never be targeted after the selection was displayed.
// /proc stat's command can include spaces and parentheses; field 3 starts
// after the last closing parenthesis, and field 22 is the process start time.
std::string startTime(int64_t pid)
{
    if (pid <= 1 || pid == getpid() || pid == getppid())
        return {};
    const std::string path = "/proc/" + std::to_string(pid);
    struct stat info {};
    if (stat(path.c_str(), &info) != 0 || info.st_uid != geteuid())
        return {};
    std::ifstream file(path + "/stat");
    std::string line;
    if (!std::getline(file, line))
        return {};
    const auto end = line.rfind(')');
    if (end == std::string::npos)
        return {};
    std::istringstream fields(line.substr(end + 1));
    std::string value;
    for (int field = 3; field <= 22; ++field)
        if (!(fields >> value))
            return {};
    if (value.empty() || value.find_first_not_of("0123456789") != std::string::npos || value == "0")
        return {};
    return value;
}

bool protectedId(const std::string& id)
{
    for (const char* prefix : {"cutefish-filemanager", "cutefish-compositor", "cutefish-dm",
                               "cutefish-session", "cutefish-services", "cutefish-appruntime",
                               "cutefish-polkit", "cutefish-lock", "cutefish-privacy", "cutefish-mountd"})
        if (id.starts_with(prefix))
            return true;
    return false;
}

bool visibleEntry(const DesktopEntryPtr& entry)
{
    return entry && !entry->hidden && !entry->noDisplay && !entry->id.empty() && !entry->name.empty();
}

void unavailable(ui::Menu& menu, const std::string& message)
{
    const size_t row = menu.addItem(message, [] {});
    menu.setItemEnabled(row, false);
}
} // namespace

SystemMenuActions::SystemMenuActions(Shell* shell) : m_shell(shell)
{
    m_subscriptions.push_back(shell->taskWindows().activeWindowChanged.connect(
        [this](uint64_t) { recordActive(); }));
    m_subscriptions.push_back(shell->tasks().windowEntryChanged.connect([this](uint64_t id) {
        if (id == m_shell->taskWindows().activeWindow())
            recordActive();
    }));
    recordActive();
}

SystemMenuActions::~SystemMenuActions()
{
    m_subscriptions.clear();
    m_confirm.reset();
}

void SystemMenuActions::recordActive()
{
    const uint64_t id = m_shell->taskWindows().activeWindow();
    const TaskWindow* window = m_shell->taskWindows().window(id);
    if (!window || !window->isTaskListWindow())
        return;
    const auto entry = m_shell->tasks().entryForWindow(id);
    if (!visibleEntry(entry))
        return;
    if (!m_recent.empty() && m_recent.front() == entry->id)
        return;
    std::erase(m_recent, entry->id);
    m_recent.insert(m_recent.begin(), entry->id);
    if (m_recent.size() > kRecentLimit)
        m_recent.resize(kRecentLimit);
}

void SystemMenuActions::addRecentItems(ui::Menu& menu)
{
    ui::Menu* recent = menu.addSubmenu(tr("Recent Items"));
    recent->setContinuousCorners(true);
    recent->setMinimumWidth(200);
    recent->onAboutToShow = [this, recent] { fillRecents(*recent); };
}

void SystemMenuActions::fillRecents(ui::Menu& menu)
{
    menu.clear();
    unavailable(menu, tr("Recent applications (this session)"));
    menu.addSeparator();
    bool any = false;
    for (const auto& id : m_recent) {
        const auto entry = m_shell->applications().byId(id);
        if (!visibleEntry(entry))
            continue;
        any = true;
        const size_t row = menu.addItem(entry->name, [this, id] { openRecent(id); });
        menu.setItemMaximumWidth(row, 240);
        if (!entry->icon.empty())
            menu.setItemIcon(row, entry->icon);
    }
    if (!any)
        unavailable(menu, tr("No recent applications"));
    menu.addSeparator();
    const size_t clear = menu.addItem(tr("Clear Recent Applications"), [this] { m_recent.clear(); });
    menu.setItemEnabled(clear, !m_recent.empty());
}

void SystemMenuActions::openRecent(const std::string& id)
{
    auto& windows = m_shell->taskWindows();
    auto& tasks = m_shell->tasks();
    // Resolve again at click time. Do not retain a stale executable or path.
    const auto entry = m_shell->applications().byId(id);
    if (!visibleEntry(entry))
        return;
    for (uint64_t windowId : windows.windows()) {
        const TaskWindow* window = windows.window(windowId);
        const auto current = tasks.entryForWindow(windowId);
        if (window && window->isTaskListWindow() && !window->parent && current && current->id == id) {
            windows.activate(windowId);
            return;
        }
    }
    m_shell->launcher().launch(*entry);
}

void SystemMenuActions::addForceQuit(ui::Menu& menu)
{
    ui::Menu* force = menu.addSubmenu(tr("Force Quit"));
    force->setContinuousCorners(true);
    force->setMinimumWidth(200);
    force->onAboutToShow = [this, force] { fillForceQuit(*force); };
}

bool SystemMenuActions::eligible(uint64_t id, const std::string& group) const
{
    auto* manager = m_shell->windowManager();
    if (!manager || m_shell->tasks().applicationOf(id) != group)
        return false;
    const TaskWindow* task = m_shell->taskWindows().window(id);
    const wm::Window* window = manager->windowById(id);
    if (!task || !task->isTaskListWindow() || !window || window->isShellWindow()
        || window->isPopup() || window->transientParent() || window->skipTaskbar()
        || window->isProtectedFromControl() || !window->hasVerifiedClientPid()
        || window->processId() <= 1 || protectedId(window->applicationId()))
        return false;
    const auto entry = m_shell->tasks().entryForWindow(id);
    if (!visibleEntry(entry) || protectedId(entry->id))
        return false;
    const int64_t pid = window->processId();
    for (const wm::Window* candidate : manager->windows()) {
        if (candidate->processId() != pid)
            continue;
        if (candidate->isShellWindow() || candidate->isProtectedFromControl()
            || protectedId(candidate->applicationId()))
            return false;
        const auto* other = m_shell->taskWindows().window(candidate->id());
        if (other && other->isTaskListWindow() && m_shell->tasks().applicationOf(candidate->id()) != group)
            return false;
    }
    return true;
}

std::vector<SystemMenuActions::Target> SystemMenuActions::targetsFor(const std::string& group) const
{
    std::vector<Target> result;
    std::set<int64_t> seen;
    auto* manager = m_shell->windowManager();
    if (!manager)
        return result;
    for (uint64_t id : m_shell->tasks().windows(group)) {
        if (!eligible(id, group))
            continue;
        const wm::Window* window = manager->windowById(id);
        const int64_t pid = window->processId();
        if (!seen.insert(pid).second)
            continue;
        const std::string start = startTime(pid);
        if (!start.empty())
            result.push_back({id, pid, start});
    }
    return result;
}

void SystemMenuActions::fillForceQuit(ui::Menu& menu)
{
    menu.clear();
    size_t count = 0;
    for (const auto& group : m_shell->tasks().applications()) {
        const auto entry = m_shell->tasks().entry(group);
        if (!visibleEntry(entry) || protectedId(entry->id))
            continue;
        auto targets = targetsFor(group);
        if (targets.empty())
            continue;
        const size_t row = menu.addItem(entry->name, [this, group, name = entry->name, targets] {
            confirm(group, name, targets);
        });
        menu.setItemMaximumWidth(row, 240);
        if (!entry->icon.empty())
            menu.setItemIcon(row, entry->icon);
        if (++count >= kForceListLimit)
            break;
    }
    if (!count)
        unavailable(menu, tr("No eligible applications"));
    menu.addSeparator();
    unavailable(menu, tr("Native Wayland applications only"));
}

void SystemMenuActions::confirm(const std::string& group, const std::string& name, std::vector<Target> targets)
{
    if (m_confirm || !m_shell->windowManager())
        return;
    // Only the targets captured when the menu was filled may be acted on;
    // no substitute process or new window is added at confirmation time.
    std::erase_if(targets, [this, &group](const Target& target) {
        return !eligible(target.window, group)
            || m_shell->windowManager()->windowById(target.window)->processId() != target.pid
            || startTime(target.pid) != target.start;
    });
    if (targets.empty())
        return;
    m_confirm = std::make_unique<ShellWindow>(m_shell, wm::WindowRole::Normal);
    m_confirm->setDialog(true);
    m_confirm->setProtectedFromControl(true);
    auto content = std::make_unique<ui::AlertView>();
    content->title()->setText(format(tr("Force quit {name}?"), {{"name", name}}));
    content->setText(tr("Unsaved changes may be lost. Only the selected applications are affected."));
    content->cancel()->setText(tr("Cancel"));
    content->confirm()->setText(tr("Force Quit"));
    content->confirm()->setDestructive(true);
    ui::DialogButton* cancel = content->cancel();
    cancel->onClicked = [this] { closeConfirm(); };
    content->confirm()->onClicked = [this, group, targets] {
        closeConfirm();
        auto* manager = m_shell->windowManager();
        if (!manager)
            return;
        for (const auto& target : targets) {
            if (!eligible(target.window, group))
                continue;
            wm::Window* window = manager->windowById(target.window);
            if (window->processId() != target.pid || startTime(target.pid) != target.start)
                continue;
            // Pin the process before signalling; a reused numeric PID must
            // not become the target of an asynchronous runtime request.
#if defined(SYS_pidfd_open) && defined(SYS_pidfd_send_signal)
            const int fd = static_cast<int>(syscall(SYS_pidfd_open, target.pid, 0));
            if (fd < 0)
                continue;
            if (startTime(target.pid) == target.start)
                syscall(SYS_pidfd_send_signal, fd, SIGKILL, nullptr, 0);
            close(fd);
#endif
        }
    };
    const double width = ui::AlertView::kWidth;
    const double height = content->heightForWidth(width);
    m_confirm->setContentView(std::move(content));
    m_confirm->surface()->setAlwaysOnTop(true);
    m_confirm->shellSurface()->setTitle(tr("Force Quit"));
    m_confirm->onCloseRequested = [this] { closeConfirm(); };
    m_confirm->window()->addShortcut(ui::NoModifier, ui::key::Escape, [this] { closeConfirm(); });
    // Return does not implicitly activate the destructive action.
    m_confirm->setSize(base::Size(int(width), int(std::ceil(height))));
    const auto size = m_confirm->size();
    const bool dark = ui::Theme::current().darkMode;
    m_confirm->setBackgroundBlur(base::Rect(0, 0, size.width(), size.height()),
        int(std::lround(ui::Theme::current().windowRadius)),
        dark ? popupGlass(0.17, 0.17, 0.19, 0.8) : popupGlass(1, 1, 1, 0.8));
    m_confirm->show();
    m_confirm->activate();
    cancel->setFocus();
}

void SystemMenuActions::closeConfirm()
{
    if (!m_confirm)
        return;
    m_confirm->hide();
    // A dialog button may be closing its own window during event dispatch.
    std::shared_ptr<ShellWindow> doomed(std::move(m_confirm));
    if (auto* loop = core::mainLoop())
        loop->post([doomed] {});
}
} // namespace cutefish::shell
