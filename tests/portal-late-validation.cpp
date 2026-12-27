// SPDX-License-Identifier: BSD-3-Clause

#include "recordedshortcutvalidator.h"

#include "base/dbus.h"
#include "base/event_loop.h"
#include "base/timer.h"

#include <cassert>
#include <chrono>
#include <iostream>
#include <memory>
#include <string>

using namespace cutefish;

using Validator = RecordedShortcutValidator;

int main(int argc, char **argv)
{
    if (argc != 3)
        return 1;

    const std::string owner = argv[1];
    const std::string scenario = argv[2];

    if (scenario != "normal" &&
        scenario != "cancel" &&
        scenario != "destroy")
        return 1;

    base::EventLoop loop;

    auto *bus = base::dbus::Connection::session(&loop);

    if (!bus)
        return 1;

    auto validator = std::make_unique<Validator>(bus);

    int completed = 0;
    bool interrupted = false;

    base::Timer interruptTimer(&loop);
    base::Timer finishTimer(&loop);

    interruptTimer.setSingleShot(true);
    finishTimer.setSingleShot(true);

    const bool queued = validator->validate(
        owner,
        2,
        4,
        [&](auto result) {
            ++completed;

            assert(scenario == "normal");
            assert(!interrupted);
            assert(completed == 1);
            assert(result);
            assert(result->keycode == 2);
            assert(result->modifiers == 4);
            assert(result->label == "Alt + 1");

            std::cout
                << "PASS: normal delayed response accepted"
                << std::endl;
        });

    assert(queued);
    assert(validator->busy());

    std::cout
        << "PASS: validation queued"
        << std::endl;

    interruptTimer.onTimeout = [&] {
        assert(validator);
        assert(validator->busy());
        assert(completed == 0);

        interrupted = true;

        if (scenario == "cancel") {
            validator->cancel();

            assert(!validator->busy());

            validator->cancel();

            std::cout
                << "PASS: pending validation cancelled"
                << std::endl;
        }

        if (scenario == "destroy") {
            validator.reset();

            std::cout
                << "PASS: pending validator destroyed"
                << std::endl;
        }
    };

    finishTimer.onTimeout = [&] {
        if (scenario == "normal") {
            assert(completed == 1);
            assert(validator);
            assert(!validator->busy());
        } else {
            assert(interrupted);
            assert(completed == 0);

            std::cout
                << "PASS: no late callback delivered"
                << std::endl;
        }

        loop.quit();
    };

    if (scenario != "normal")
        interruptTimer.start(
            std::chrono::milliseconds(300));

    finishTimer.start(
        std::chrono::milliseconds(2300));

    const int result = loop.run();

    assert(result == 0);

    validator.reset();

    std::cout
        << "PASS: " << scenario
        << " completed cleanly"
        << std::endl;

    return 0;
}
