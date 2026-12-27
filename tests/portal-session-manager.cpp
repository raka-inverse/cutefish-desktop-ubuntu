#include "globalshortcutssessionmanager.h"

#include <cassert>
#include <iostream>
#include <type_traits>

using Manager = GlobalShortcutsSessionManager;

int main()
{
    static_assert(!std::is_copy_constructible_v<Manager>);
    static_assert(!std::is_copy_assignable_v<Manager>);
    static_assert(Manager::maxSessions == 64);

    std::cout << "PASS: manager constraints\n";

    assert(Manager::validSessionPath(
        "/org/freedesktop/portal/desktop/session/1_42/discord"));

    std::cout << "PASS: valid Discord session\n";

    assert(Manager::validSessionPath(
        "/org/freedesktop/portal/desktop/session/1_88/token_123"));

    std::cout << "PASS: valid session token\n";

    assert(!Manager::validSessionPath(""));

    std::cout << "PASS: empty path rejected\n";

    assert(!Manager::validSessionPath(
        "/org/freedesktop/portal/desktop/session/"));

    std::cout << "PASS: missing session ID rejected\n";

    assert(!Manager::validSessionPath(
        "/org/freedesktop/portal/desktop/request/1_42/test"));

    std::cout << "PASS: request path rejected\n";

    assert(!Manager::validSessionPath(
        "/org/freedesktop/portal/desktop/session/../test"));

    std::cout << "PASS: traversal rejected\n";

    assert(!Manager::validSessionPath(
        "/org/freedesktop/portal/desktop/session/1_42//test"));

    std::cout << "PASS: double slash rejected\n";

    assert(!Manager::validSessionPath(
        "/org/freedesktop/portal/desktop/session/1_42/test/"));

    std::cout << "PASS: trailing slash rejected\n";

    assert(!Manager::validSessionPath(
        "/org/freedesktop/portal/desktop/session/1_42/test-name"));

    std::cout << "PASS: invalid D-Bus character rejected\n";

    assert(!Manager::validSessionPath(
        "/org/freedesktop/portal/desktop/session/1_42/test\n"));

    std::cout << "PASS: control character rejected\n";

    assert(!Manager::validSessionPath(
        "/org/freedesktop/portal/desktop/session/" +
        std::string(513, 'a')));

    std::cout << "PASS: oversized path rejected\n";

    std::cout << "All session manager path tests passed\n";
}
