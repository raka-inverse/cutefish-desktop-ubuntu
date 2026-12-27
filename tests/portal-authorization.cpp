#include "portal_authorization.h"
#include "portal_owner.h"

#include <cassert>
#include <iostream>
#include <string>

using namespace cutefish::accelerators;

int main()
{
    sd_bus *bus = nullptr;

    if (sd_bus_open_user(&bus) < 0) {
        std::cerr << "FAIL: session bus\n";
        return 1;
    }

    std::cout << "PASS: session bus connected\n";

    assert(!PortalAuthorization::verifyIdentity(nullptr, ":1.1"));
    assert(!PortalAuthorization::verifyIdentity(bus, ""));
    assert(!PortalAuthorization::verifyIdentity(bus, "org.example.Fake"));

    std::cout << "PASS: invalid sender rejected\n";

    const char *self = nullptr;

    if (sd_bus_get_unique_name(bus, &self) < 0 || !self) {
        std::cerr << "FAIL: own unique name\n";
        sd_bus_unref(bus);
        return 1;
    }

    assert(!PortalAuthorization::verifyIdentity(bus, self));

    std::cout << "PASS: unrelated same-user process rejected\n";

    sd_bus_message *reply = nullptr;

    int r = sd_bus_call_method(
            bus,
            "org.freedesktop.DBus",
            "/org/freedesktop/DBus",
            "org.freedesktop.DBus",
            "GetNameOwner",
            nullptr,
            &reply,
            "s",
            PortalOwner::serviceName);

    if (r < 0) {
        std::cerr << "FAIL: portal unavailable\n";
        sd_bus_unref(bus);
        return 1;
    }

    const char *name = nullptr;

    if (sd_bus_message_read(reply, "s", &name) <= 0 || !name) {
        sd_bus_message_unref(reply);
        sd_bus_unref(bus);
        return 1;
    }

    const std::string backend(name);
    sd_bus_message_unref(reply);

    std::cout << "Portal owner: " << backend << '\n';

    PortalOwner owner;
    owner.update(backend);

    assert(!owner.accepts(backend));

    const auto generation = owner.generation();

    if (!PortalAuthorization::verifyIdentity(bus, backend)) {
        std::cerr << "FAIL: backend identity verification\n";
        sd_bus_unref(bus);
        return 1;
    }

    std::cout << "PASS: backend executable identity\n";

    assert(owner.verify(backend, generation));
    assert(owner.accepts(backend));
    assert(!owner.accepts(self));

    std::cout << "PASS: authorized owner accepted\n";

    owner.update("");

    assert(!owner.accepts(backend));
    assert(!owner.verify(backend, generation));

    std::cout << "PASS: disconnected owner rejected\n";

    sd_bus_unref(bus);

    std::cout << "All authorization tests passed\n";
}
