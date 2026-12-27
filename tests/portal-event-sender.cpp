#include "portal_event_sender.h"

#include <cassert>
#include <cstring>
#include <iostream>

using namespace cutefish::accelerators;

struct Events {
    int activated = 0;
    int deactivated = 0;
};

static int receive(sd_bus_message *message,
                   void *userdata,
                   sd_bus_error *)
{
    auto &events = *static_cast<Events *>(userdata);

    const char *session = nullptr;
    const char *id = nullptr;
    uint64_t timestamp = 0;

    assert(sd_bus_message_read(
        message, "sst", &session, &id, &timestamp) > 0);

    assert(std::strcmp(session, "test-session") == 0);
    assert(std::strcmp(id, "push-to-talk") == 0);
    assert(timestamp > 0);

    const char *member = sd_bus_message_get_member(message);

    if (std::strcmp(member, "Activated") == 0)
        ++events.activated;
    else if (std::strcmp(member, "Deactivated") == 0)
        ++events.deactivated;

    return 0;
}

static void drain(sd_bus *bus)
{
    int result;
    while ((result = sd_bus_process(bus, nullptr)) > 0) {}
    assert(result >= 0);
}

int main()
{
    sd_bus *sender = nullptr;
    sd_bus *receiver = nullptr;
    sd_bus *observer = nullptr;

    assert(sd_bus_open_user(&sender) >= 0);
    assert(sd_bus_open_user(&receiver) >= 0);
    assert(sd_bus_open_user(&observer) >= 0);

    Events expected;
    Events unexpected;

    const char *name = nullptr;

    assert(sd_bus_get_unique_name(receiver, &name) >= 0);

    assert(sd_bus_match_signal(
        receiver, nullptr, nullptr,
        PortalEventSender::path,
        PortalEventSender::interface,
        nullptr, receive, &expected) >= 0);

    assert(sd_bus_match_signal(
        observer, nullptr, nullptr,
        PortalEventSender::path,
        PortalEventSender::interface,
        nullptr, receive, &unexpected) >= 0);

    PortalOwner owner;

    assert(owner.update(name));

    assert(!PortalEventSender::send(
        sender, owner, "test-session", "push-to-talk", true, 100));

    std::cout << "PASS: unverified destination rejected\n";

    // Test-only authorization of our isolated receiver.
    assert(owner.verify(name, owner.generation()));

    assert(PortalEventSender::send(
        sender, owner, "test-session", "push-to-talk", true, 101));

    assert(PortalEventSender::send(
        sender, owner, "test-session", "push-to-talk", false, 102));

    assert(sd_bus_flush(sender) >= 0);

    for (int i = 0; i < 50; ++i) {
        drain(receiver);
        drain(observer);

        if (expected.activated == 1 &&
            expected.deactivated == 1)
            break;

        assert(sd_bus_wait(receiver, 20000) >= 0);
    }

    assert(expected.activated == 1);
    assert(expected.deactivated == 1);

    std::cout << "PASS: activation delivered\n";
    std::cout << "PASS: deactivation delivered\n";

    assert(sd_bus_wait(observer, 100000) >= 0);
    drain(observer);

    assert(unexpected.activated == 0);
    assert(unexpected.deactivated == 0);

    std::cout << "PASS: unrelated connection received no events\n";

    owner.revoke();

    assert(!PortalEventSender::send(
        sender, owner, "test-session", "push-to-talk", true, 103));

    std::cout << "PASS: revoked owner rejected\n";

    sd_bus_flush_close_unref(sender);
    sd_bus_flush_close_unref(receiver);
    sd_bus_flush_close_unref(observer);

    std::cout << "All event delivery tests passed\n";
}
