// SPDX-License-Identifier: BSD-3-Clause

#include "shortcutrecordingguard.h"

#include <cassert>
#include <iostream>
#include <string>
#include <type_traits>

using Result = ShortcutInhibition::Result;

struct MockBus
{
    inline static bool connectResult = true;
    inline static bool connected = false;
    inline static bool replaceOwner = false;

    inline static Result acquireResult = Result::Success;
    inline static Result releaseResult = Result::Success;

    inline static int connections = 0;
    inline static int disconnections = 0;
    inline static int acquisitions = 0;
    inline static int releases = 0;

    static void reset()
    {
        connectResult = true;
        connected = false;
        replaceOwner = false;

        acquireResult = Result::Success;
        releaseResult = Result::Success;

        connections = 0;
        disconnections = 0;
        acquisitions = 0;
        releases = 0;
    }

    bool connect()
    {
        ++connections;
        connected = connectResult;
        return connected;
    }

    void disconnect()
    {
        if (connected)
            ++disconnections;

        connected = false;
    }

    std::string compositorOwner() const
    {
        if (!connected)
            return {};

        if (replaceOwner && acquisitions > 0)
            return ":1.99";

        return ":1.42";
    }

    Result request(const std::string &owner, bool enable)
    {
        assert(connected);
        assert(owner == ":1.42");

        if (enable) {
            ++acquisitions;
            return acquireResult;
        }

        ++releases;
        return releaseResult;
    }
};

using Guard = BasicShortcutRecordingGuard<MockBus>;

static_assert(!std::is_copy_constructible_v<Guard>);
static_assert(!std::is_copy_assignable_v<Guard>);

int main()
{
    MockBus::reset();

    {
        Guard guard;

        assert(!guard.active());
        assert(guard.stop());

        assert(!guard.start(""));
        assert(!guard.start("org.cutefish.Shortcuts1"));

        assert(MockBus::connections == 0);
    }

    std::cout << "PASS: invalid owner rejected\n";

    MockBus::reset();

    {
        Guard guard;

        MockBus::connectResult = false;

        assert(!guard.start(":1.42"));
        assert(!guard.active());
        assert(MockBus::acquisitions == 0);
    }

    std::cout << "PASS: connection failure handled\n";

    MockBus::reset();

    {
        Guard guard;

        assert(!guard.start(":1.99"));

        assert(MockBus::acquisitions == 0);
        assert(MockBus::disconnections == 1);
        assert(!MockBus::connected);
    }

    std::cout << "PASS: compositor owner mismatch rejected\n";

    MockBus::reset();

    {
        Guard guard;

        assert(guard.start(":1.42"));
        assert(guard.active());

        assert(!guard.start(":1.42"));

        assert(MockBus::acquisitions == 1);

        assert(guard.stop());
        assert(!guard.active());

        assert(guard.stop());

        assert(MockBus::releases == 1);
        assert(MockBus::disconnections == 1);
    }

    std::cout << "PASS: acquire and release\n";
    std::cout << "PASS: duplicate recording rejected\n";
    std::cout << "PASS: repeated release handled\n";

    MockBus::reset();

    {
        Guard guard;

        assert(guard.start(":1.42"));
    }

    assert(MockBus::releases == 1);
    assert(MockBus::disconnections == 1);
    assert(!MockBus::connected);

    std::cout << "PASS: destructor cleanup\n";

    MockBus::reset();

    {
        Guard guard;

        MockBus::acquireResult = Result::Rejected;

        assert(!guard.start(":1.42"));
        assert(!guard.active());

        assert(MockBus::releases == 0);
        assert(!MockBus::connected);
    }

    std::cout << "PASS: rejected acquisition\n";

    MockBus::reset();

    {
        Guard guard;

        MockBus::acquireResult = Result::Uncertain;

        assert(!guard.start(":1.42"));
        assert(!guard.active());

        assert(MockBus::releases == 1);
        assert(!MockBus::connected);
    }

    std::cout << "PASS: uncertain acquisition cleanup\n";

    MockBus::reset();

    {
        Guard guard;

        MockBus::releaseResult = Result::Uncertain;

        assert(guard.start(":1.42"));

        assert(!guard.stop());
        assert(!guard.active());

        assert(MockBus::releases == 1);
        assert(MockBus::disconnections == 1);
        assert(!MockBus::connected);
    }

    std::cout << "PASS: uncertain release disconnect\n";

    MockBus::reset();

    {
        Guard guard;

        MockBus::replaceOwner = true;

        assert(!guard.start(":1.42"));
        assert(!guard.active());

        assert(MockBus::acquisitions == 1);
        assert(MockBus::releases == 1);
        assert(!MockBus::connected);
    }

    std::cout << "PASS: owner replacement during acquisition\n";

    MockBus::reset();

    {
        Guard guard;

        for (int i = 0; i < 10000; ++i) {
            assert(guard.start(":1.42"));
            assert(guard.active());

            assert(guard.stop());
            assert(!guard.active());
        }

        assert(MockBus::connections == 10000);
        assert(MockBus::acquisitions == 10000);
        assert(MockBus::releases == 10000);
        assert(MockBus::disconnections == 10000);
    }

    std::cout << "PASS: 10000 recording cycles\n";
    std::cout << "ALL RECORDING GUARD TESTS PASSED\n";
}
