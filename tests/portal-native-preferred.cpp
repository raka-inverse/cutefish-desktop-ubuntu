// SPDX-License-Identifier: BSD-3-Clause

#include "shortcutpreferredresolver.h"

#include "base/dbus.h"
#include "base/event_loop.h"

#include <cassert>
#include <iostream>
#include <optional>
#include <string>
#include <utility>

using namespace cutefish;

using Resolver = ShortcutPreferredResolver;
using Draft = Resolver::Draft;

int main(int argc, char **argv)
{
    if (argc != 3)
        return 1;

    const std::string owner = argv[1];
    const std::string scenario = argv[2];

    base::EventLoop loop;

    auto *bus = base::dbus::Connection::session(&loop);

    if (!bus)
        return 1;

    Resolver resolver(
        bus,
        [&owner](const std::string &current) {
            return current == owner;
        });

    Draft::Entries entries;

    bool expectSuccess = false;

    if (scenario == "mixed") {
        expectSuccess = true;

        entries = {
            {"mute", "Toggle Mute",
             std::string("CTRL+SHIFT+m")},
            {"ptt", "Push to Talk",
             std::nullopt},
            {"deafen", "Toggle Deafen",
             std::string("CTRL+SHIFT+m")},
            {"overlay", "Toggle Overlay",
             std::string("CTRL+SHIFT+o")},
            {"camera", "Toggle Camera",
             std::string("CTRL+SHIFT+n")}
        };
    } else if (scenario == "complete") {
        expectSuccess = true;

        entries = {
            {"mute", "Toggle Mute",
             std::string("CTRL+SHIFT+m")},
            {"camera", "Toggle Camera",
             std::string("CTRL+SHIFT+n")}
        };
    } else {
        std::string trigger;

        if (scenario == "denied")
            trigger = "CTRL+SHIFT+x";
        else if (scenario == "malformed")
            trigger = "CTRL+SHIFT+b";
        else if (scenario == "partial-zero")
            trigger = "CTRL+SHIFT+p";
        else
            return 1;

        entries = {
            {"mute", "Toggle Mute",
             std::string("CTRL+SHIFT+m")},
            {"invalid", "Invalid shortcut",
             trigger}
        };
    }

    int completed = 0;

    const bool started = resolver.start(
        owner,
        std::move(entries),
        [&](std::optional<Draft> draft) {
            ++completed;

            assert(completed == 1);
            assert(!resolver.busy());

            if (!expectSuccess) {
                assert(!draft);

                std::cout
                    << "PASS: entire draft rejected for "
                    << scenario << std::endl;

                loop.quit();
                return;
            }

            assert(draft);
            assert(draft->active());

            if (scenario == "mixed") {
                assert(draft->size() == 5);
                assert(!draft->complete());

                assert(draft->assignment(0));
                assert(!draft->assignment(1));
                assert(!draft->assignment(2));
                assert(!draft->assignment(3));
                assert(draft->assignment(4));

                assert(draft->assignment(0)->keycode == 50);
                assert(draft->assignment(0)->modifiers == 3);
                assert(draft->assignment(4)->keycode == 49);
                assert(draft->assignment(4)->modifiers == 3);

                assert(draft->nextUnassigned() == 1);

                std::cout
                    << "PASS: available defaults populated\n"
                    << "PASS: missing trigger preserved\n"
                    << "PASS: duplicate requires manual input\n"
                    << "PASS: unavailable shortcut preserved\n"
                    << "PASS: resolution continues after conflict\n";
            } else {
                assert(draft->size() == 2);
                assert(draft->complete());

                assert(draft->assignment(0));
                assert(draft->assignment(1));

                std::cout
                    << "PASS: all defaults resolved\n";
            }

            loop.quit();
        });

    assert(started);
    assert(resolver.busy());

    const int result = loop.run();

    assert(completed == 1);
    assert(!resolver.busy());

    std::cout << "PASS: " << scenario
              << " completed cleanly" << std::endl;

    return result;
}
