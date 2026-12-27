#include "globalshortcutsregistrationportal.h"

#include "base/event_loop.h"

#include <cassert>
#include <iostream>
#include <type_traits>

using namespace cutefish;

class TestPortal final : public GlobalShortcutsRegistrationPortal
{
public:
    using GlobalShortcutsRegistrationPortal::GlobalShortcutsRegistrationPortal;

protected:
    void listShortcuts(MethodCall &call) override
    {
        call.reply(uint32_t(2), VariantMap{});
    }

    void configureShortcuts(MethodCall &call) override
    {
        call.replyError(
            "org.freedesktop.DBus.Error.NotSupported",
            "Configuration is not implemented in this test");
    }
};

static_assert(!std::is_abstract_v<TestPortal>);
static_assert(!std::is_copy_constructible_v<TestPortal>);

int main()
{
    base::EventLoop loop;

    auto *bus = base::dbus::Connection::session(&loop);

    if (!bus)
        return 1;

    std::cout << "PASS: Toolkit session connected"
              << std::endl;

    TestPortal portal(bus);

    assert(portal.pendingRequests() == 0);
    assert(portal.pendingTransactions() == 0);
    assert(portal.activeRegistrations() == 0);
    assert(portal.pendingCleanup() == 0);

    std::cout << "PASS: empty request registry"
              << std::endl;

    if (!portal.publish()) {
        std::cerr << "FAIL: portal publication\n";
        return 1;
    }

    std::cout << "PASS: GlobalShortcuts interface published"
              << std::endl;

    if (!bus->requestName("org.cutefish.TestPortal")) {
        std::cerr << "FAIL: test service ownership\n";
        return 1;
    }

    base::dbus::Object control(
        bus,
        "/org/cutefish/TestControl",
        "org.cutefish.TestControl");

    control.addMethod(
        "Pending", "", "u",
        [&portal](base::dbus::MethodCall &call) {
            call.reply(uint32_t(portal.pendingRequests()));
        });

    control.addMethod(
        "Quit", "", "",
        [&loop, &portal](base::dbus::MethodCall &call) {
            portal.shutdown();
            assert(portal.pendingRequests() == 0);
    assert(portal.pendingTransactions() == 0);
    assert(portal.activeRegistrations() == 0);
    assert(portal.pendingCleanup() == 0);

            call.reply();

            loop.post([&loop] {
                loop.quit();
            });
        });

    if (!control.publish())
        return 1;

    std::cout << "PASS: test service ready"
              << std::endl;

    const int result = loop.run();

    std::cout << "PASS: clean portal shutdown"
              << std::endl;

    return result;
}
