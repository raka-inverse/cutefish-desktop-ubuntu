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

#include <atomic>
#include <thread>
#include <chrono>

static std::atomic<int> acquired{0}, released{0};
static std::atomic<bool> recording{false};

struct SimGuard {
    bool start(const std::string &) {
        std::this_thread::sleep_for(std::chrono::milliseconds(450));
        const bool wasActive = recording.exchange(true);
        assert(!wasActive);
        ++acquired;
        std::cout << "ACQUIRED" << std::endl;
        return true;
    }
    bool stop() {
        if (recording.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(450));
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
        return worker.start(owner, std::move(cb));
    }
    bool stop(Callback cb) override {
        return worker.stop(std::move(cb));
    }
    void cancel() override { worker.cancel(); }
};

int main(int argc, char **argv)
{
    if (argc != 2)
        return 1;

    const std::string owner = argv[1];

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


    bool approved = false;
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
                    ++completed;

                    assert(completed == 1);
                    if (batch) { assert(!recording); assert(acquired == released); }

                    if (!batch) {
                        std::cout
                            << "RESULT: cancelled"
                            << std::endl;
                    } else {
                        assert(batch->sealed());
                        assert(batch->size() == 3);

                        const auto *mute = batch->item(0);
                        const auto *ptt = batch->item(1);
                        const auto *camera = batch->item(2);

                        assert(mute);
                        assert(ptt);
                        assert(camera);

                        assert(mute->entry.id == "mute");
                        assert(ptt->entry.id == "ptt");
                        assert(camera->entry.id == "camera");

                        assert(mute->entry.keycode == 50);
                        assert(mute->entry.modifiers == 3);

                        assert(ptt->entry.keycode == 2);
                        assert(ptt->entry.modifiers == 4);

                        assert(camera->entry.keycode == 49);
                        assert(camera->entry.modifiers == 3);

                        std::cout
                            << "\n=== APPROVAL BATCH ===\n"
                            << batch->summary()
                            << "\n=== END BATCH ===\n"
                            << std::endl;

                        approved = true;

                        std::cout
                            << "PASS: automatic assignments preserved\n"
                            << "PASS: manual assignment included\n"
                            << "PASS: approval batch sealed\n"
                            << std::endl;
                    }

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

    if (!approved) {
        std::cout
            << "TEST CANCELLED BY USER"
            << std::endl;
        return 2;
    }

    assert(acquired >= 1);

    std::cout
        << "ALL ASYNC PREFILL GUI TESTS PASSED"
        << std::endl;

    return 0;
}
