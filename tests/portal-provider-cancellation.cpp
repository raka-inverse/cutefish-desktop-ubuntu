// SPDX-License-Identifier: BSD-3-Clause

#include "nativeshortcutconfigurationprovider.h"
#include "shortcutpreferredresolver.h"

#include "base/event_loop.h"
#include "ui/application.h"

#include <cassert>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <utility>

using namespace cutefish;

using Dialog = NativeShortcutConfigurationProvider;
using Resolver = ShortcutPreferredResolver;
using Draft = Resolver::Draft;
using Batch = Dialog::Batch;

#include <cstdlib>
#include <atomic>
#include <thread>
#include <chrono>

static std::atomic<int> acquired{0}, released{0};
static std::atomic<bool> recording{false};

static std::atomic<int> waiting{0};
static std::atomic<bool> resumeWorker{false};
static int target = 0;
static int starts = 0, stops = 0;

static void pausePhase(int phase)
{
    if (phase != target)
        return;
    waiting.store(phase);
    for (int i = 0; i < 400; ++i) {
        if (resumeWorker.load())
            return;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    std::cerr << "FAIL: cancellation did not arrive while worker was paused" << std::endl;
    std::abort();
}

struct SimGuard {
    bool start(const std::string &) {
        pausePhase(1);
        const bool wasActive = recording.exchange(true);
        assert(!wasActive);
        ++acquired;
        std::cout << "ACQUIRED" << std::endl;
        return true;
    }
    bool stop() {
        if (recording.load()) {
            pausePhase(2);
            recording = false;
            ++released;
            std::cout << "RELEASED" << std::endl;
        }
        return true;
    }
};

struct Simulation final : ShortcutRecordingInterface {
    BasicShortcutAsyncRecording<SimGuard> worker;
    explicit Simulation(base::ThreadPool &pool) : worker(pool) {}
    bool start(const std::string &owner, Callback cb) override {
        return worker.start(owner, [cb = std::move(cb)](bool ok) {
            ++starts;
            cb(ok);
        });
    }
    bool stop(Callback cb) override {
        return worker.stop([cb = std::move(cb)](bool ok) {
            ++stops;
            cb(ok);
        });
    }
    void cancel() override { worker.cancel(); }
};

int main(int argc, char **argv)
{
    if (argc != 3)
        return 1;

    const std::string owner = argv[1];

    const std::string mode = argv[2];
    if (mode != "acquire" && mode != "release")
        return 1;
    target = mode == "acquire" ? 1 : 2;

    ui::Application application(argc, argv);

    application.setApplicationId(
        "org.cutefish.ShortcutPrefillTest");

    auto *bus = application.sessionBus();

    if (!bus)
        return 1;

    Resolver resolver(
        bus,
        [&owner](const std::string &current) {
            return current == owner;
        });

    std::shared_ptr<Dialog> dialog;

    base::ThreadPool pool(1);
    auto simulation = std::make_shared<Simulation>(pool);
    int completed = 0;


    bool cancelled = false;
    base::Timer interrupt(&application.loop());
    interrupt.onTimeout = [&] {
        if (waiting.load() != target || cancelled)
            return;
        interrupt.stop();
        assert(dialog && dialog->active() && dialog->busy());
        assert(completed == 0);
        assert(recording.load() == (target == 2));
        cancelled = true;
        dialog->cancel();
        dialog->cancel();
        assert(completed == 1 && !dialog->active());
        resumeWorker.store(true);
        std::cout << "PASS: cancelled during " << mode << std::endl;
    };
    interrupt.start(std::chrono::milliseconds(15));

    bool failed = false;

    Draft::Entries entries{
        {"mute", "Toggle Mute",
         std::string("CTRL+SHIFT+m")},

        {"ptt", "Push to Talk",
         std::nullopt},

        {"camera", "Toggle Camera",
         std::string("CTRL+SHIFT+n")}
    };

    std::cout
        << "Resolving application defaults..."
        << std::endl;

    const bool started = resolver.start(
        owner,
        std::move(entries),
        [&](std::optional<Draft> draft) {
            if (!draft) {
                std::cerr
                    << "FAIL: preferred resolution"
                    << std::endl;

                failed = true;
                application.quit(1);
                return;
            }

            assert(!resolver.busy());
            assert(draft->active());
            assert(draft->size() == 3);

            assert(draft->assignment(0));
            assert(!draft->assignment(1));
            assert(draft->assignment(2));

            assert(draft->assignment(0)->keycode == 50);
            assert(draft->assignment(0)->modifiers == 3);
            assert(draft->assignment(2)->keycode == 49);
            assert(draft->assignment(2)->modifiers == 3);

            assert(draft->nextUnassigned() == 1);
            assert(!draft->complete());

            std::cout
                << "PASS: Toggle Mute automatically populated\n"
                << "PASS: Push to Talk requires manual input\n"
                << "PASS: Toggle Camera automatically populated\n"
                << std::endl;

            dialog = std::make_shared<Dialog>(
                bus, &application.loop(), simulation);

            const bool shown = dialog->show(
                owner,
                "com.discordapp.Discord",
                std::move(*draft),
                [&](std::optional<Batch> batch) {
                    assert(cancelled && !batch);
                    ++completed;

                    assert(completed == 1);
                    application.loop().post([&] {
                        dialog.reset();

                        std::cout
                            << "PASS: dialog destroyed"
                            << std::endl;

                        pool.post([&application] { application.loop().post([&application] { application.quit(); }); });
                    });
                });

            if (!shown) {
                std::cerr
                    << "FAIL: prepared dialog creation"
                    << std::endl;

                failed = true;
                application.quit(1);
                return;
            }

            assert(dialog->active());

            std::cout
                << "PASS: prepared dialog opened"
                << std::endl;
        });

    if (!started || failed)
        return 1;

    const int result = application.run();

    if (failed || result != 0)
        return 1;

    assert(completed == 1);
    assert(acquired == released);
    assert(!recording);
    assert(!dialog);

    std::cout
        << "\n=== FINAL STATISTICS ===\n"
        << "Recording acquired: " << acquired << '\n'
        << "Recording released: " << released << '\n'
        << "Callbacks completed: " << completed << '\n'
        << std::endl;

    assert(cancelled);
    assert(acquired == 1 && released == 1);
    assert(starts == (target == 2 ? 1 : 0));
    assert(stops == 0);
    std::cout << "PASS: no approval, no late worker callback, one release" << std::endl;
    return 0;
}
