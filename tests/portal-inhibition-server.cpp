#include <systemd/sd-bus.h>

#include <cassert>
#include <cstring>
#include <iostream>
#include <string>

struct Server {
    std::string owner;
    bool running = true;
    bool timeoutNext = false;
};

static int inhibit(sd_bus_message *message,
                   void *userdata,
                   sd_bus_error *)
{
    auto &server = *static_cast<Server *>(userdata);

    int enable = 0;

    if (sd_bus_message_read(message, "b", &enable) <= 0)
        return -EINVAL;

    const char *sender = sd_bus_message_get_sender(message);

    if (!sender)
        return -EINVAL;

    if (!server.owner.empty() && server.owner != sender)
        return sd_bus_reply_method_errorf(
            message,
            SD_BUS_ERROR_ACCESS_DENIED,
            "Another recorder owns inhibition");

    if (enable)
        server.owner = sender;
    else
        server.owner.clear();

    std::cout << "Inhibition=" << enable
              << " sender=" << sender << std::endl;

    if (enable && server.timeoutNext) {
        server.timeoutNext = false;

        std::cout << "Simulating lost reply" << std::endl;

        return 1;
    }

    return sd_bus_reply_method_return(message, "");
}

static int active(sd_bus_message *message,
                  void *userdata,
                  sd_bus_error *)
{
    auto &server = *static_cast<Server *>(userdata);

    return sd_bus_reply_method_return(
        message, "b", int(!server.owner.empty()));
}

static int timeoutNext(sd_bus_message *message,
                       void *userdata,
                       sd_bus_error *)
{
    auto &server = *static_cast<Server *>(userdata);

    server.timeoutNext = true;

    return sd_bus_reply_method_return(message, "");
}

static int ownerChanged(sd_bus_message *message,
                        void *userdata,
                        sd_bus_error *)
{
    auto &server = *static_cast<Server *>(userdata);

    const char *name = nullptr;
    const char *oldOwner = nullptr;
    const char *newOwner = nullptr;

    if (sd_bus_message_read(
            message, "sss",
            &name, &oldOwner, &newOwner) <= 0)
        return 0;

    if (!server.owner.empty() &&
        server.owner == name &&
        newOwner[0] == '\0') {
        server.owner.clear();

        std::cout << "Disconnected owner cleaned"
                  << std::endl;
    }

    return 0;
}

static int quit(sd_bus_message *message,
                void *userdata,
                sd_bus_error *)
{
    auto &server = *static_cast<Server *>(userdata);

    server.running = false;

    return sd_bus_reply_method_return(message, "");
}

static const sd_bus_vtable methods[] = {
    SD_BUS_VTABLE_START(0),

    SD_BUS_METHOD(
        "preventProcessingAccelerators",
        "b", "", inhibit,
        SD_BUS_VTABLE_UNPRIVILEGED),

    SD_BUS_METHOD(
        "Active", "", "b", active,
        SD_BUS_VTABLE_UNPRIVILEGED),

    SD_BUS_METHOD(
        "TimeoutNext", "", "", timeoutNext,
        SD_BUS_VTABLE_UNPRIVILEGED),

    SD_BUS_METHOD(
        "Quit", "", "", quit,
        SD_BUS_VTABLE_UNPRIVILEGED),

    SD_BUS_VTABLE_END
};

int main()
{
    Server server;
    sd_bus *bus = nullptr;

    assert(sd_bus_open_user(&bus) >= 0);

    assert(sd_bus_add_object_vtable(
        bus, nullptr,
        "/org/cutefish/Shortcuts1",
        "org.cutefish.Shortcuts1",
        methods, &server) >= 0);

    assert(sd_bus_match_signal(
        bus, nullptr,
        "org.freedesktop.DBus",
        "/org/freedesktop/DBus",
        "org.freedesktop.DBus",
        "NameOwnerChanged",
        ownerChanged, &server) >= 0);

    assert(sd_bus_request_name(
        bus, "org.cutefish.Shortcuts1", 0) >= 0);

    std::cout << "PASS: mock compositor ready"
              << std::endl;

    while (server.running) {
        const int result = sd_bus_process(bus, nullptr);

        assert(result >= 0);

        if (result == 0)
            assert(sd_bus_wait(bus, UINT64_MAX) >= 0);
    }

    sd_bus_flush_close_unref(bus);

    std::cout << "PASS: mock compositor shutdown\n";
}
