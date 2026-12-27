#include "globalshortcutsinterface.h"

#include <string_view>
#include <type_traits>

using Interface = GlobalShortcutsInterface;

static_assert(std::is_abstract_v<Interface>);

static_assert(std::has_virtual_destructor_v<Interface>);

static_assert(!std::is_copy_constructible_v<Interface>);

static_assert(!std::is_copy_assignable_v<Interface>);

static_assert(
    std::string_view(Interface::path) ==
    "/org/freedesktop/portal/desktop");

static_assert(
    std::string_view(Interface::interface) ==
    "org.freedesktop.impl.portal.GlobalShortcuts");

class TestPortal final : public Interface
{
public:
    using Interface::Interface;

protected:
    void createSession(MethodCall &) override {}
    void bindShortcuts(MethodCall &) override {}
    void listShortcuts(MethodCall &) override {}
    void configureShortcuts(MethodCall &) override {}
};

static_assert(!std::is_abstract_v<TestPortal>);

static_assert(
    std::is_constructible_v<
        TestPortal,
        cutefish::base::dbus::Connection *>);

int main()
{
    return 0;
}
