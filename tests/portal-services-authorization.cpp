#include "servicesowner.h"
#include "frontendowner.h"

#include <cassert>
#include <iostream>
#include <string>

using cutefish::portal::ServicesAuthorization;
using cutefish::portal::ServicesOwner;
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

    const auto services = lookup(
        bus, ServicesOwner::service);

    const auto frontend = lookup(
        bus, FrontendOwner::service);

    const auto backend = lookup(
        bus, "org.freedesktop.impl.portal.desktop.cutefish");

    assert(!services.empty());
    assert(!frontend.empty());
    assert(!backend.empty());

    std::cout << "Services: " << services << '\n';
    std::cout << "Frontend: " << frontend << '\n';
    std::cout << "Backend: " << backend << '\n';

    assert(services != frontend);
    assert(services != backend);

    std::cout << "PASS: separate service owners\n";

    assert(!ServicesOwner::authorize(nullptr, services));
    assert(!ServicesOwner::authorize(bus, ""));

    std::cout << "PASS: invalid sender rejected\n";

    assert(ServicesOwner::ownsName(bus, services));

    std::cout << "PASS: services ownership\n";

    if (!ServicesAuthorization::verifyIdentity(
                bus, services)) {
        std::cerr << "FAIL: services identity verification\n";
        sd_bus_unref(bus);
        return 1;
    }

    std::cout << "PASS: services executable and session\n";

    assert(ServicesOwner::authorize(bus, services));

    std::cout << "PASS: services fully authorized\n";

    assert(!ServicesOwner::authorize(bus, frontend));

    std::cout << "PASS: frontend rejected as services\n";

    assert(!ServicesOwner::authorize(bus, backend));

    std::cout << "PASS: backend rejected as services\n";

    assert(!FrontendOwner::authorize(bus, services));

    std::cout << "PASS: services rejected as frontend\n";

    const char *self = nullptr;

    assert(sd_bus_get_unique_name(bus, &self) >= 0);
    assert(self);

    assert(!ServicesAuthorization::verifyIdentity(bus, self));

    std::cout << "PASS: unrelated local process rejected\n";

    assert(lookup(bus, ServicesOwner::service) == services);

    std::cout << "PASS: stable services ownership\n";

    const auto compositorOwner = lookup(
        bus, "org.cutefish.Shortcuts1");

    assert(!compositorOwner.empty());

    assert(!ServicesAuthorization::verifyIdentity(
        bus, compositorOwner));

    assert(!ServicesOwner::authorize(
        bus, compositorOwner));

    std::cout << "PASS: compositor rejected as permission service\n";

    sd_bus_flush_close_unref(bus);

    std::cout << "All services authorization tests passed\n";
}
