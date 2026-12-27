#include "base/dbus.h"
#include "base/event_loop.h"
#include "portal_shortcut_registry.h"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <string>

using namespace cutefish;
using Registry = accelerators::PortalShortcutRegistry;
using MethodCall = base::dbus::MethodCall;

int main()
{
    base::EventLoop loop;

    auto *bus = base::dbus::Connection::session(&loop);

    if (!bus)
        return 1;

    Registry registry;

    std::map<std::string, std::set<std::string>> bindings;

    std::optional<MethodCall> withheld;

    base::dbus::Object object(
        bus,
        "/org/cutefish/Shortcuts1",
        "org.cutefish.Shortcuts1");

    object.addMethod(
        "RegisterPortalShortcut",
        "ssuus", "b",
        [&](MethodCall &call) {
            std::string session;
            std::string id;
            std::string snapshot;

            uint32_t keycode = 0;
            uint32_t modifiers = 0;

            if (!call.read(session, id, keycode,
                           modifiers, snapshot)) {
                call.replyError(
                    "org.freedesktop.DBus.Error.InvalidArgs",
                    "Invalid registration");
                return;
            }

            if (!snapshot.starts_with("v1:")) {
                call.reply(false);
                return;
            }

            const bool added = registry.add({
                session, id, keycode, modifiers
            });

            if (added)
                bindings[session].insert(id);

            std::cout << "Register " << id
                      << " result=" << added
                      << std::endl;

            // Simulate registration succeeding while
            // the reply never reaches the client in time.
            if (id == "timeout" && added) {
                withheld.emplace(call);
                return;
            }

            call.reply(added);
        });

    object.addMethod(
        "ClosePortalSession",
        "s", "",
        [&](MethodCall &call) {
            std::string session;

            if (!call.read(session)) {
                call.replyError(
                    "org.freedesktop.DBus.Error.InvalidArgs",
                    "Invalid session");
                return;
            }

            registry.removeSession(session);
            bindings.erase(session);

            std::cout << "Cleanup " << session << std::endl;

            call.reply();
        });

    object.addMethod(
        "BindingCount",
        "", "u",
        [&](MethodCall &call) {
            uint32_t count = 0;

            for (const auto &[session, ids] : bindings)
                count += static_cast<uint32_t>(ids.size());

            call.reply(count);
        });

    object.addMethod(
        "Quit", "", "",
        [&](MethodCall &call) {
            call.reply();

            loop.post([&loop] {
                loop.quit();
            });
        });

    if (!object.publish())
        return 1;

    if (!bus->requestName("org.cutefish.Shortcuts1"))
        return 1;

    std::cout << "PASS: registration server ready"
              << std::endl;

    return loop.run();
}
