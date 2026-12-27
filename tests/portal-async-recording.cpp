// SPDX-License-Identifier: BSD-3-Clause

#include "shortcutasyncrecording.h"

#include "base/event_loop.h"
#include "base/timer.h"

#include <atomic>
#include <cassert>
#include <chrono>
#include <iostream>
#include <memory>
#include <string>
#include <thread>

using namespace cutefish;
using namespace std::chrono_literals;

struct MockGuard
{
    inline static std::atomic<int> started{0};
    inline static std::atomic<int> acquired{0};
    inline static std::atomic<int> released{0};
    inline static std::atomic<int> held{0};

    inline static std::thread::id mainThread;

    bool active = false;

    bool start(const std::string &owner)
    {
        assert(std::this_thread::get_id() != mainThread);
        assert(owner == ":1.42");

        ++started;

        std::this_thread::sleep_for(300ms);

        assert(!active);

        active = true;

        ++acquired;
        ++held;

        return true;
    }

    bool stop()
    {
        if (!active)
            return true;

        assert(std::this_thread::get_id() != mainThread);

        std::this_thread::sleep_for(100ms);

        active = false;

        ++released;
        --held;

        return true;
    }

    ~MockGuard()
    {
        assert(!active);
    }
};

using Recording =
    BasicShortcutAsyncRecording<MockGuard>;

int main(int argc, char **argv)
{
    if (argc != 2)
        return 1;

    const std::string scenario = argv[1];

    if (scenario != "normal" &&
        scenario != "cancel" &&
        scenario != "destroy" &&
        scenario != "active-cancel" &&
        scenario != "release-cancel")
        return 1;

    base::EventLoop loop;
    base::ThreadPool pool(1);

    MockGuard::mainThread =
        std::this_thread::get_id();

    auto recording =
        std::make_unique<Recording>(pool);

    int heartbeat = 0;
    int acquiredCallbacks = 0;
    int releasedCallbacks = 0;

    bool interrupted = false;

    base::Timer heartbeatTimer(&loop);
    base::Timer finishTimer(&loop);

    heartbeatTimer.onTimeout = [&] {
        ++heartbeat;

        if (interrupted || !recording)
            return;

        if (MockGuard::started.load() == 0)
            return;

        if (scenario == "cancel" ||
            scenario == "destroy") {
            assert(recording->state() ==
                   Recording::State::Acquiring);

            interrupted = true;

            if (scenario == "cancel") {
                recording->cancel();

                assert(!recording->busy());

                std::cout
                    << "PASS: acquisition cancelled"
                    << std::endl;
            } else {
                recording.reset();

                std::cout
                    << "PASS: destroyed during acquisition"
                    << std::endl;
            }
        }
    };

    heartbeatTimer.start(20ms);

    assert(!recording->start("", [](bool) {}));

    assert(!recording->start(
        "org.cutefish.Shortcuts1", [](bool) {}));

    assert(recording->start(
        ":1.42",
        [&](bool success) {
            assert(std::this_thread::get_id() ==
                   MockGuard::mainThread);

            assert(success);
            assert(recording);
            assert(recording->active());

            ++acquiredCallbacks;

            std::cout
                << "PASS: acquisition on worker thread"
                << std::endl;

            std::cout
                << "PASS: callback on main thread"
                << std::endl;

            if (scenario == "active-cancel") {
                interrupted = true;
                recording->cancel();

                assert(!recording->busy());

                std::cout
                    << "PASS: active recording cancelled"
                    << std::endl;

                return;
            }

            assert(recording->stop(
                [&](bool released) {
                    assert(released);

                    assert(std::this_thread::get_id() ==
                           MockGuard::mainThread);

                    ++releasedCallbacks;

                    assert(!recording->busy());

                    std::cout
                        << "PASS: asynchronous release"
                        << std::endl;
                }));

            if (scenario == "release-cancel") {
                interrupted = true;

                assert(recording->state() ==
                       Recording::State::Releasing);

                recording->cancel();

                std::cout
                    << "PASS: cancelled during release"
                    << std::endl;
            }
        }));

    assert(recording->busy());

    assert(!recording->start(
        ":1.42", [](bool) {}));

    std::cout
        << "PASS: concurrent acquisition rejected"
        << std::endl;

    finishTimer.setSingleShot(true);

    finishTimer.onTimeout = [&] {
        heartbeatTimer.stop();

        std::cout
            << "Event loop heartbeat: "
            << heartbeat << std::endl;

        assert(heartbeat >= 10);

        assert(MockGuard::acquired == 1);
        assert(MockGuard::released == 1);
        assert(MockGuard::held == 0);

        if (scenario == "normal") {
            assert(acquiredCallbacks == 1);
            assert(releasedCallbacks == 1);
        } else if (scenario == "cancel" ||
                   scenario == "destroy") {
            assert(interrupted);
            assert(acquiredCallbacks == 0);
            assert(releasedCallbacks == 0);
        } else {
            assert(interrupted);
            assert(acquiredCallbacks == 1);
            assert(releasedCallbacks == 0);
        }

        std::cout
            << "PASS: event loop remained responsive\n"
            << "PASS: inhibition released exactly once\n"
            << "PASS: no unexpected callback\n"
            << std::endl;

        recording.reset();

        loop.quit();
    };

    finishTimer.start(1200ms);

    const int result = loop.run();

    pool.shutdown();

    assert(result == 0);

    std::cout
        << "PASS: " << scenario
        << " completed cleanly"
        << std::endl;

    return 0;
}
