#include "globalshortcutssessionportal.h"

#include <cassert>
#include <iostream>
#include <type_traits>

using Portal = GlobalShortcutsSessionPortal;

class TestPortal final : public Portal
{
public:
    using Portal::Portal;

protected:
    void bindShortcuts(MethodCall &) override {}
    void listShortcuts(MethodCall &) override {}
    void configureShortcuts(MethodCall &) override {}
};

int main()
{
    static_assert(std::is_abstract_v<Portal>);
    static_assert(!std::is_abstract_v<TestPortal>);

    std::cout << "PASS: CreateSession implemented\n";

    static_assert(std::is_constructible_v<
        TestPortal,
        Portal::Connection *,
        Portal::Manager::Cleanup>);

    std::cout << "PASS: portal constructor contract\n";

    assert(Portal::validRequestPath(
        "/org/freedesktop/portal/desktop/request/1_42/discord"));

    std::cout << "PASS: valid Discord request\n";

    assert(Portal::validRequestPath(
        "/org/freedesktop/portal/desktop/request/1_99/token_123"));

    std::cout << "PASS: valid request token\n";

    assert(!Portal::validRequestPath(""));

    std::cout << "PASS: empty request rejected\n";

    assert(!Portal::validRequestPath(
        "/org/freedesktop/portal/desktop/request/"));

    std::cout << "PASS: missing request ID rejected\n";

    assert(!Portal::validRequestPath(
        "/org/freedesktop/portal/desktop/session/1_42/discord"));

    std::cout << "PASS: session path rejected as request\n";

    assert(!Portal::validRequestPath(
        "/org/freedesktop/portal/desktop/request/../test"));

    std::cout << "PASS: traversal rejected\n";

    assert(!Portal::validRequestPath(
        "/org/freedesktop/portal/desktop/request/1_42//test"));

    std::cout << "PASS: double slash rejected\n";

    assert(!Portal::validRequestPath(
        "/org/freedesktop/portal/desktop/request/1_42/test/"));

    std::cout << "PASS: trailing slash rejected\n";

    assert(!Portal::validRequestPath(
        "/org/freedesktop/portal/desktop/request/1_42/test-name"));

    std::cout << "PASS: invalid character rejected\n";

    assert(!Portal::validRequestPath(
        "/org/freedesktop/portal/desktop/request/" +
        std::string(513, 'a')));

    std::cout << "PASS: oversized request rejected\n";

    std::cout << "All CreateSession contract tests passed\n";
}
