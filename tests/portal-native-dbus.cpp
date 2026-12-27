#include "base/dbus.h"
#include "base/event_loop.h"

#include <cstdint>
#include <iostream>
#include <string>

using namespace cutefish;

int main()
{
    base::EventLoop loop;

    auto *bus = base::dbus::Connection::session(&loop);

    if (!bus) {
        std::cerr << "FAIL: session bus unavailable\n";
        return 1;
    }

    std::cout << "PASS: native Toolkit connection" << std::endl;

    base::dbus::Object object(
        bus,
        "/org/cutefish/Test",
        "org.cutefish.Test");

    object.addMethod(
        "Resolve",
        "s",
        "uuss",
        [](base::dbus::MethodCall &call) {
            std::string trigger;

            if (!call.read(trigger)) {
                call.replyError(
                    "org.freedesktop.DBus.Error.InvalidArgs",
                    "Invalid trigger");
                return;
            }

            const auto sender = call.message().sender();

            if (sender.empty() || sender.front() != ':') {
                call.replyError(
                    "org.freedesktop.DBus.Error.AccessDenied",
                    "Missing sender");
                return;
            }

            std::cout << "Sender: " << sender << std::endl;

            if (trigger == "CTRL+SHIFT+m") {
                call.reply(
                    uint32_t(50),
                    uint32_t(3),
                    std::string("Ctrl + Shift + M"),
                    std::string("v1:50:3:109:pc:Ctrl + Shift + M"));
                return;
            }

            call.reply(
                uint32_t(0),
                uint32_t(0),
                std::string{},
                std::string{});
        },
        {{"trigger"},
         {"keycode", "modifiers", "label", "snapshot"}});

    object.addMethod(
        "Permission",
        "s",
        "ua{sv}",
        [](base::dbus::MethodCall &call) {
            std::string action;

            if (!call.read(action)) {
                call.replyError(
                    "org.freedesktop.DBus.Error.InvalidArgs",
                    "Invalid action");
                return;
            }

            base::dbus::VariantMap results;

            if (action == "allow") {
                results.emplace(
                    "approved",
                    base::dbus::Variant(true));

                call.reply(uint32_t(0), results);
                return;
            }

            call.reply(uint32_t(1), results);
        },
        {{"action"}, {"response", "results"}});

    object.addMethod(
        "Quit", "", "",
        [&loop](base::dbus::MethodCall &call) {
            call.reply();

            loop.post([&loop] {
                loop.quit();
            });
        });

    if (!object.publish()) {
        std::cerr << "FAIL: object publication\n";
        return 1;
    }

    std::cout << "PASS: native object published" << std::endl;

    if (!bus->requestName("org.cutefish.Test")) {
        std::cerr << "FAIL: service ownership\n";
        return 1;
    }

    std::cout << "PASS: service name acquired" << std::endl;

    return loop.run();
}
