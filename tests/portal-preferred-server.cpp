// SPDX-License-Identifier: BSD-3-Clause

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

    if (!bus)
        return 1;

    base::dbus::Object object(
        bus,
        "/org/cutefish/Shortcuts1",
        "org.cutefish.Shortcuts1");

    object.addMethod(
        "ResolvePortalShortcut",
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

            std::cout << "Resolve: " << trigger
                      << std::endl;

            if (trigger == "CTRL+SHIFT+m") {
                call.reply(
                    uint32_t(50),
                    uint32_t(3),
                    std::string("Ctrl + Shift + M"),
                    std::string(
                        "v1:50:3:109:pc:Ctrl + Shift + M"));
                return;
            }

            if (trigger == "CTRL+SHIFT+n") {
                call.reply(
                    uint32_t(49),
                    uint32_t(3),
                    std::string("Ctrl + Shift + N"),
                    std::string(
                        "v1:49:3:110:pc:Ctrl + Shift + N"));
                return;
            }

            if (trigger == "CTRL+SHIFT+x") {
                call.replyError(
                    "org.freedesktop.DBus.Error.AccessDenied",
                    "Simulated authorization failure");
                return;
            }

            if (trigger == "CTRL+SHIFT+b") {
                call.reply(
                    uint32_t(48),
                    uint32_t(3),
                    std::string("Ctrl + Shift + B"),
                    std::string("invalid-snapshot"));
                return;
            }

            if (trigger == "CTRL+SHIFT+p") {
                call.reply(
                    uint32_t(0),
                    uint32_t(3),
                    std::string{},
                    std::string{});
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
        "Quit", "", "",
        [&loop](base::dbus::MethodCall &call) {
            call.reply();

            loop.post([&loop] {
                loop.quit();
            });
        });

    if (!object.publish())
        return 1;

    if (!bus->requestName("org.cutefish.Shortcuts1"))
        return 1;

    std::cout << "PASS: preferred resolver server ready"
              << std::endl;

    return loop.run();
}
