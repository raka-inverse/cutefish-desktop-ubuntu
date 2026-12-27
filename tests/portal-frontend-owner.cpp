#include "frontendowner.h"

#include <cassert>
#include <iostream>
#include <string>

using cutefish::portal::FrontendOwner;

static std::string lookup(sd_bus *bus, const char *service)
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

    if (sd_bus_open_user(&bus) < 0)
        return 1;

    std::cout << "PASS: session bus connected\n";

    const auto frontend = lookup(
        bus, FrontendOwner::service);

    const auto backend = lookup(
        bus, "org.freedesktop.impl.portal.desktop.cutefish");

    assert(!frontend.empty());
    assert(!backend.empty());

    std::cout << "Frontend: " << frontend << '\n';
    std::cout << "Backend: " << backend << '\n';

    assert(!FrontendOwner::authorize(nullptr, frontend));
    assert(!FrontendOwner::authorize(bus, ""));
    assert(!FrontendOwner::authorize(bus, FrontendOwner::service));

    std::cout << "PASS: invalid sender rejected\n";

    const char *self = nullptr;

    assert(sd_bus_get_unique_name(bus, &self) >= 0);
    assert(self);

    assert(!FrontendOwner::ownsName(bus, self));
    assert(!FrontendOwner::authorize(bus, self));

    std::cout << "PASS: unrelated process rejected\n";

    assert(FrontendOwner::ownsName(bus, frontend));

    std::cout << "PASS: frontend owns expected name\n";

    assert(!FrontendOwner::ownsName(bus, backend));

    std::cout << "PASS: backend ownership rejected\n";

    assert(FrontendOwner::authorize(bus, frontend));

    std::cout << "PASS: frontend fully authorized\n";

    assert(!FrontendOwner::authorize(bus, backend));

    std::cout << "PASS: backend authorization rejected\n";

    assert(!FrontendOwner::authorize(bus, ":999999.999999"));

    std::cout << "PASS: nonexistent owner rejected\n";

    assert(lookup(bus, FrontendOwner::service) == frontend);

    std::cout << "PASS: owner remains stable\n";

    sd_bus_flush_close_unref(bus);

    std::cout << "All frontend ownership tests passed\n";
}
