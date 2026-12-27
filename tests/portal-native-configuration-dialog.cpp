// SPDX-License-Identifier: BSD-3-Clause

#include "shortcutconfigurationdialog.h"

#include "base/event_loop.h"
#include "ui/application.h"

#include <cassert>
#include <functional>
#include <iostream>
#include <memory>
#include <optional>
#include <string>

using namespace cutefish;

using Dialog = ShortcutConfigurationDialog;
using Batch = Dialog::Batch;

int main(int argc, char **argv)
{
    if (argc != 2)
        return 1;

    const std::string owner = argv[1];

    ui::Application application(argc, argv);

    application.setApplicationId(
        "org.cutefish.NativeConfigurationDialogTest");

    auto *bus = application.sessionBus();

    if (!bus)
        return 1;

    std::shared_ptr<Dialog> dialog;

    int opened = 0;
    int completed = 0;
    int acquired = 0;
    int released = 0;

    bool recording = false;
    bool failed = false;

    std::function<void()> openDialog;

    openDialog = [&] {
        ++opened;

        dialog = std::make_shared<Dialog>(
            bus, &application.loop());

        const std::string appName =
            opened == 1
                ? "Discord"
                : "OBS Studio";

        Dialog::Draft::Entries entries;

        if (opened == 1) {
            entries = {
                {"mute", "Toggle Mute", std::nullopt},
                {"ptt", "Push to Talk", std::nullopt}
            };
        } else {
            entries = {
                {"stream", "Start Streaming", std::nullopt},
                {"camera", "Toggle Camera", std::nullopt},
                {"record", "Start Recording", std::nullopt}
            };
        }

        std::cout << "\nOPENING: " << appName
                  << std::endl;

        const int current = opened;

        const bool shown = dialog->show(
            owner,
            appName,
            std::move(entries),

            [&] {
                assert(!recording);

                recording = true;
                ++acquired;

                std::cout
                    << "TEST: recording acquired"
                    << std::endl;

                return true;
            },

            [&] {
                assert(recording);

                recording = false;
                ++released;

                std::cout
                    << "TEST: recording released"
                    << std::endl;
            },

            [&, current, appName](
                    std::optional<Batch> batch) {
                ++completed;

                assert(!recording);
                assert(acquired == released);
                assert(completed == current);

                std::cout << "COMPLETED: "
                          << appName << std::endl;

                if (batch) {
                    assert(batch->sealed());

                    std::cout
                        << "\n=== RETURNED APPROVAL BATCH ===\n"
                        << batch->summary()
                        << "\n=== END BATCH ===\n"
                        << std::endl;
                } else {
                    std::cout
                        << "RESULT: cancelled"
                        << std::endl;
                }

                if (current == 1) {
                    if (!batch ||
                        batch->size() != 2 ||
                        batch->item(0)->entry.id != "mute" ||
                        batch->item(1)->entry.id != "ptt" ||
                        batch->item(0)->entry.keycode != 50 ||
                        batch->item(0)->entry.modifiers != 3 ||
                        batch->item(1)->entry.keycode != 2 ||
                        batch->item(1)->entry.modifiers != 4) {
                        std::cerr
                            << "FAIL: unexpected first batch"
                            << std::endl;

                        failed = true;
                        application.quit(1);
                        return;
                    }

                    std::cout
                        << "PASS: Discord approval returned"
                        << std::endl;

                    application.loop().post([&] {
                        dialog.reset();

                        std::cout
                            << "PASS: first dialog destroyed"
                            << std::endl;

                        openDialog();
                    });

                    return;
                }

                if (batch) {
                    std::cerr
                        << "FAIL: expected OBS cancellation"
                        << std::endl;

                    failed = true;
                    application.quit(1);
                    return;
                }

                std::cout
                    << "PASS: OBS cancellation returned"
                    << std::endl;

                application.loop().post([&] {
                    dialog.reset();

                    std::cout
                        << "PASS: second dialog destroyed"
                        << std::endl;

                    application.quit();
                });
            });

        if (!shown) {
            std::cerr << "FAIL: dialog creation"
                      << std::endl;

            failed = true;
            application.quit(1);
            return;
        }

        assert(dialog->active());

        std::cout << "PASS: dialog opened"
                  << std::endl;
    };

    openDialog();

    if (failed)
        return 1;

    const int result = application.run();

    if (failed || result != 0)
        return 1;

    assert(opened == 2);
    assert(completed == 2);
    assert(acquired == released);
    assert(!recording);
    assert(!dialog);

    std::cout << "\n=== FINAL STATISTICS ===\n"
              << "Dialogs opened: " << opened << '\n'
              << "Callbacks completed: " << completed << '\n'
              << "Recording acquired: " << acquired << '\n'
              << "Recording released: " << released << '\n'
              << std::endl;

    std::cout
        << "ALL NATIVE CONFIGURATION DIALOG TESTS PASSED"
        << std::endl;

    return 0;
}
