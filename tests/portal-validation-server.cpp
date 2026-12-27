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
        "DescribePortalShortcut",
        "uu",
        "ss",
        [](base::dbus::MethodCall &call) {
            uint32_t keycode = 0;
            uint32_t modifiers = 0;

            if (!call.read(keycode, modifiers)) {
                call.replyError(
                    "org.freedesktop.DBus.Error.InvalidArgs",
                    "Invalid arguments");
                return;
            }

            std::cout << "Validate keycode=" << keycode
                      << " modifiers=" << modifiers
                      << std::endl;

            if (keycode == 50 && modifiers == 3) {
                call.reply(
                    std::string("Ctrl + Shift + M"),
                    std::string(
                        "v1:50:3:109:pc:Ctrl + Shift + M"));
                return;
            }

            if (keycode == 50 && modifiers == 8) {
                call.reply(
                    std::string("Command + M"),
                    std::string(
                        "v1:50:8:109:command:Command + M"));
                return;
            }

            if (keycode == 2 && modifiers == 4) {
                call.reply(
                    std::string("Alt + 1"),
                    std::string("v1:2:4:49:pc:Alt + 1"));
                return;
            }

            if (keycode == 51) {
                call.reply(
                    std::string("Ctrl + M"),
                    std::string("v1:50:2:109:pc:Ctrl + M"));
                return;
            }

            if (keycode == 52) {
                call.reply(
                    std::string("Ctrl + N"),
                    std::string("v1:52:2:110:pc:Ctrl + M"));
                return;
            }

            if (keycode == 53) {
                call.replyError(
                    "org.freedesktop.DBus.Error.AccessDenied",
                    "Simulated authorization failure");
                return;
            }

            if (keycode == 54) {
                call.reply(
                    std::string("Ctrl + X"),
                    std::string("v1:"));
                return;
            }

            // Simulate a reserved or conflicting shortcut.
            call.reply(std::string{}, std::string{});
        },
        {{"keycode", "modifiers"},
         {"label", "snapshot"}});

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

    std::cout << "PASS: validation server ready"
              << std::endl;

    return loop.run();
}
