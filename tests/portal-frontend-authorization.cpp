#include "frontendauthorization.h"
#include "portal_authorization.h"

#include <cassert>
#include <iostream>
#include <string>

using cutefish::portal::FrontendAuthorization;
using cutefish::accelerators::PortalAuthorization;

static std::string getOwner(sd_bus *bus, const char *service)
{
    sd_bus_message *reply = nullptr;

    const int result = sd_bus_call_method(
        bus,
        "org.freedesktop.DBus",
        "/org/freedesktop/DBus",
        "org.freedesktop.DBus",
        "GetNameOwner",
        nullptr,
        &reply,
        "s",
        service);

    if (result < 0)
        return {};

    const char *name = nullptr;
    std::string owner;

    if (sd_bus_message_read(reply, "s", &name) > 0 && name)
        owner = name;

    sd_bus_message_unref(reply);
    return owner;
}

int main()
{
    sd_bus *bus = nullptr;

    if (sd_bus_open_user(&bus) < 0) {
        std::cerr << "FAIL: session bus connection\n";
        return 1;
    }

    std::cout << "PASS: session bus connected\n";

    const auto frontend = getOwner(
        bus, "org.freedesktop.portal.Desktop");

    const auto backend = getOwner(
        bus, "org.freedesktop.impl.portal.desktop.cutefish");

    if (frontend.empty() || backend.empty()) {
        std::cerr << "FAIL: portal service unavailable\n";
        sd_bus_unref(bus);
        return 1;
    }

    std::cout << "Frontend: " << frontend << '\n';
    std::cout << "Backend: " << backend << '\n';

    assert(frontend != backend);

    std::cout << "PASS: separate D-Bus owners\n";

    assert(!FrontendAuthorization::verifyIdentity(nullptr, frontend));
    assert(!FrontendAuthorization::verifyIdentity(bus, ""));
    assert(!FrontendAuthorization::verifyIdentity(
        bus, "org.freedesktop.portal.Desktop"));

    std::cout << "PASS: invalid caller rejected\n";

    const char *self = nullptr;

    assert(sd_bus_get_unique_name(bus, &self) >= 0);
    assert(self);

    assert(!FrontendAuthorization::verifyIdentity(bus, self));

    std::cout << "PASS: unrelated process rejected\n";

    assert(FrontendAuthorization::verifyIdentity(bus, frontend));

    std::cout << "PASS: frontend identity verified\n";

    assert(!FrontendAuthorization::verifyIdentity(bus, backend));

    std::cout << "PASS: backend rejected as frontend\n";

    assert(PortalAuthorization::verifyIdentity(bus, backend));

    std::cout << "PASS: backend identity verified\n";

    assert(!PortalAuthorization::verifyIdentity(bus, frontend));

    std::cout << "PASS: frontend rejected as backend\n";

    assert(getOwner(
        bus, "org.freedesktop.portal.Desktop") == frontend);

    assert(getOwner(
        bus, "org.freedesktop.impl.portal.desktop.cutefish") == backend);

    std::cout << "PASS: stable service ownership\n";

    sd_bus_flush_close_unref(bus);

    std::cout << "All frontend authorization tests passed\n";
}
