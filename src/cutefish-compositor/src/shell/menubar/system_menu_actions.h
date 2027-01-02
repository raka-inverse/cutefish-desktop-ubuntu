// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "base/signal.h"

namespace cutefish::ui {
class Menu;
}

namespace cutefish::shell {
class Shell;
class ShellWindow;

// System menu actions separate from exported app menus. Recents are bounded,
// in-memory desktop-entry IDs only, not window titles or document paths.
class SystemMenuActions
{
public:
    explicit SystemMenuActions(Shell* shell);
    ~SystemMenuActions();
    void addRecentItems(ui::Menu& menu);
    void addForceQuit(ui::Menu& menu);

private:
    struct Target {
        uint64_t window;
        int64_t pid;
        std::string start;
    };
    void recordActive();
    void fillRecents(ui::Menu& menu);
    void openRecent(const std::string& desktopId);
    void fillForceQuit(ui::Menu& menu);
    std::vector<Target> targetsFor(const std::string& group) const;
    bool eligible(uint64_t id, const std::string& group) const;
    void confirm(const std::string& group, const std::string& name, std::vector<Target> targets);
    void closeConfirm();

    Shell* m_shell;
    std::vector<std::string> m_recent;
    std::vector<base::Subscription> m_subscriptions;
    std::unique_ptr<ShellWindow> m_confirm;
};
}
