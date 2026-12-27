// SPDX-License-Identifier: BSD-3-Clause

#include "shortcutrecordinginterface.h"
#include "shortcutinhibitionbus.h"

#include "base/event_loop.h"
#include "base/timer.h"

#include <chrono>
#include <iostream>
#include <string>

using namespace cutefish;
using namespace std::chrono_literals;

int main()
{
    base::EventLoop loop;

    ShortcutInhibitionBus probe;

    if (!probe.connect()) {
        std::cerr << "FAIL: session bus connection\n";
        return 1;
    }

    const auto owner = probe.compositorOwner();

    if (owner.empty()) {
        std::cerr << "FAIL: compositor authorization\n";
        return 1;
    }

    std::cout << "Compositor owner: "
              << owner << std::endl;

    probe.disconnect();

    std::cout << "PASS: compositor identity verified"
              << std::endl;

    ShortcutRecordingRuntime runtime;
    NativeShortcutRecording recording(runtime);

    base::Timer releaseTimer(&loop);
    base::Timer watchdog(&loop);
    base::Timer heartbeat(&loop);

    releaseTimer.setSingleShot(true);
    watchdog.setSingleShot(true);

    int acquisitions = 0;
    int releases = 0;
    int ticks = 0;

    bool failed = false;

    heartbeat.onTimeout = [&] {
        ++ticks;
    };

    watchdog.onTimeout = [&] {
        std::cerr
            << "FAIL: watchdog timeout"
            << std::endl;

        failed = true;

        recording.cancel();
        loop.quit();
    };

    releaseTimer.onTimeout = [&] {
        std::cout
            << "Requesting inhibition release..."
            << std::endl;

        const bool queued = recording.stop(
            [&](bool released) {
                if (!released) {
                    std::cerr
                        << "FAIL: release not confirmed"
                        << std::endl;

                    failed = true;
                    recording.cancel();
                    loop.quit();
                    return;
                }

                ++releases;

                watchdog.stop();
                heartbeat.stop();

                std::cout
                    << "PASS: compositor release acknowledged"
                    << std::endl;

                loop.quit();
            });

        if (!queued) {
            std::cerr
                << "FAIL: release could not be queued"
                << std::endl;

            failed = true;
            recording.cancel();
            loop.quit();
        }
    };

    heartbeat.start(20ms);
    watchdog.start(5s);

    std::cout
        << "Requesting real compositor inhibition..."
        << std::endl;

    const bool queued = recording.start(
        owner,
        [&](bool acquired) {
            if (!acquired) {
                std::cerr
                    << "FAIL: acquisition rejected"
                    << std::endl;

                failed = true;
                loop.quit();
                return;
            }

            ++acquisitions;

            std::cout
                << "PASS: compositor acquisition acknowledged"
                << std::endl;

            std::cout
                << "Holding inhibition for 1 second..."
                << std::endl;

            releaseTimer.start(1s);
        });

    if (!queued) {
        std::cerr
            << "FAIL: acquisition could not be queued"
            << std::endl;

        return 1;
    }

    const int result = loop.run();

    std::cout
        << "\n=== FINAL STATISTICS ===\n"
        << "Acquired: " << acquisitions << '\n'
        << "Released: " << releases << '\n'
        << "Heartbeat: " << ticks << '\n'
        << std::endl;

    if (failed ||
        result != 0 ||
        acquisitions != 1 ||
        releases != 1 ||
        ticks < 10)
        return 1;

    std::cout
        << "ALL REAL INHIBITION TRANSPORT TESTS PASSED"
        << std::endl;

    return 0;
}
