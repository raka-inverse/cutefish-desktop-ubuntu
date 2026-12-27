#include "compositorowner.h"
#include "frontendowner.h"

#include <cassert>
#include <iostream>
#include <string>

using cutefish::portal::CompositorAuthorization;
using cutefish::portal::CompositorOwner;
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

    const auto compositor = lookup(
        bus, CompositorOwner::service);

    const auto frontend = lookup(
        bus, FrontendOwner::service);

    const auto backend = lookup(
        bus, "org.freedesktop.impl.portal.desktop.cutefish");

    assert(!compositor.empty());
    assert(!frontend.empty());
    assert(!backend.empty());

    std::cout << "Compositor: " << compositor << '\n';
    std::cout << "Frontend: " << frontend << '\n';
    std::cout << "Backend: " << backend << '\n';

    assert(compositor != frontend);
    assert(compositor != backend);

    std::cout << "PASS: separate service owners\n";

    assert(!CompositorOwner::authorize(nullptr, compositor));
    assert(!CompositorOwner::authorize(bus, ""));

    std::cout << "PASS: invalid sender rejected\n";

    assert(CompositorOwner::ownsName(bus, compositor));

    std::cout << "PASS: compositor ownership\n";

    if (!CompositorAuthorization::verifyIdentity(
                bus, compositor)) {
        std::cerr << "FAIL: compositor identity verification\n";
        sd_bus_unref(bus);
        return 1;
    }

    std::cout << "PASS: compositor executable and session\n";

    assert(CompositorOwner::authorize(bus, compositor));

    std::cout << "PASS: compositor fully authorized\n";

    assert(!CompositorOwner::authorize(bus, frontend));

    std::cout << "PASS: frontend rejected as compositor\n";

    assert(!CompositorOwner::authorize(bus, backend));

    std::cout << "PASS: backend rejected as compositor\n";

    assert(!FrontendOwner::authorize(bus, compositor));

    std::cout << "PASS: compositor rejected as frontend\n";

    const char *self = nullptr;

    assert(sd_bus_get_unique_name(bus, &self) >= 0);
    assert(self);

    assert(!CompositorAuthorization::verifyIdentity(bus, self));

    std::cout << "PASS: unrelated local process rejected\n";

    assert(lookup(bus, CompositorOwner::service) == compositor);

    std::cout << "PASS: stable compositor ownership\n";

    sd_bus_flush_close_unref(bus);

    std::cout << "All compositor authorization tests passed\n";
}
