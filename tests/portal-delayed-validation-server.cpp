// SPDX-License-Identifier: BSD-3-Clause

#include "base/dbus.h"
#include "base/event_loop.h"
#include "base/timer.h"

#include <chrono>
#include <cstdint>
#include <iostream>
#include <memory>

using namespace cutefish;

int main()
{
    base::EventLoop loop;

    auto *bus = base::dbus::Connection::session(&loop);

    if (!bus)
        return 1;

    using Call = base::dbus::MethodCall;

    std::shared_ptr<Call> pending;

    base::Timer timer(&loop);

    timer.setSingleShot(true);

    timer.onTimeout = [&] {
        if (!pending)
            return;

        std::cout
            << "SERVER: sending delayed response"
            << std::endl;

        pending->reply(
            std::string("Alt + 1"),
            std::string("v1:2:4:49:pc:Alt + 1"));

        pending.reset();

        std::cout
            << "SERVER: delayed response completed"
            << std::endl;
    };

    base::dbus::Object object(
        bus,
        "/org/cutefish/Shortcuts1",
        "org.cutefish.Shortcuts1");

    object.addMethod(
        "DescribePortalShortcut",
        "uu",
        "ss",
        [&](Call &call) {
            uint32_t keycode = 0;
            uint32_t modifiers = 0;

            if (!call.read(keycode, modifiers) ||
                keycode != 2 ||
                modifiers != 4 ||
                pending) {
                call.replyError(
                    "org.freedesktop.DBus.Error.InvalidArgs",
                    "Unexpected validation request");
                return;
            }

            std::cout
                << "SERVER: validation pending"
                << std::endl;

            pending = std::make_shared<Call>(call);

            timer.start(std::chrono::milliseconds(1500));
        },
        {{"keycode", "modifiers"},
         {"label", "snapshot"}});

    object.addMethod(
        "Quit", "", "",
        [&](Call &call) {
            if (pending) {
                call.replyError(
                    "org.freedesktop.DBus.Error.Failed",
                    "Validation still pending");
                return;
            }

            call.reply();

            loop.post([&loop] {
                loop.quit();
            });
        });

    if (!object.publish())
        return 1;

    if (!bus->requestName("org.cutefish.Shortcuts1"))
        return 1;

    std::cout
        << "PASS: delayed validation server ready"
        << std::endl;

    return loop.run();
}
