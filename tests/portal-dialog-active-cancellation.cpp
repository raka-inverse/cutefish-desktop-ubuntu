// SPDX-License-Identifier: BSD-3-Clause

#include "shortcutconfigurationdialog.h"

#include "base/event_loop.h"
#include "ui/application.h"

#include <cassert>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <utility>

using namespace cutefish;

using Dialog = ShortcutConfigurationDialog;
using Draft = Dialog::Draft;
using Batch = Dialog::Batch;

int main(int argc, char **argv)
{
    ui::Application application(argc, argv);

    application.setApplicationId(
        "org.cutefish.DialogCancellationTest");

    auto *bus = application.sessionBus();

    if (!bus)
        return 1;

    auto dialog = std::make_shared<Dialog>(
        bus, &application.loop());

    Draft draft;

    assert(draft.begin({
        {"mute", "Toggle Mute",
         std::string("CTRL+SHIFT+m")},
        {"ptt", "Push to Talk", std::nullopt}
    }));

    assert(draft.assign(0, {
        50,
        3,
        "Ctrl + Shift + M",
        "v1:50:3:109:pc:Ctrl + Shift + M"
    }));

    int completed = 0;
    int acquired = 0;
    int released = 0;

    const bool shown = dialog->showPrepared(
        ":1.42",
        "Discord",
        std::move(draft),

        [&] {
            assert(acquired == 0);
            ++acquired;

            std::cout
                << "PASS: recording acquired"
                << std::endl;

            application.loop().post([&] {
                assert(dialog);
                assert(dialog->active());
                assert(dialog->busy());
                assert(acquired == 1);
                assert(released == 0);

                std::cout
                    << "PASS: recording confirmed active"
                    << std::endl;

                dialog->cancel();

                assert(!dialog->active());
                assert(!dialog->busy());
                assert(completed == 1);
                assert(released == 1);

                std::cout
                    << "PASS: active recording cancelled"
                    << std::endl;

                dialog->cancel();
                dialog->cancel();

                assert(completed == 1);
                assert(released == 1);

                std::cout
                    << "PASS: no duplicate release"
                    << std::endl;

                application.loop().post([&] {
                    dialog.reset();

                    assert(completed == 1);
                    assert(acquired == 1);
                    assert(released == 1);

                    std::cout
                        << "PASS: active dialog destroyed"
                        << std::endl;

                    application.quit();
                });
            });
            return true;
        },

        [&] {
            assert(released == 0);
            assert(acquired == 1);
            ++released;
            std::cout << "PASS: recording released"
                      << std::endl;
        },

        [&](std::optional<Batch> batch) {
            ++completed;
            assert(acquired == 1);
            assert(released == 1);

            assert(completed == 1);
            assert(!batch);

            std::cout
                << "PASS: cancellation returned no approval"
                << std::endl;
        });

    assert(shown);
    assert(dialog->active());

    std::cout
        << "PASS: prepared dialog opened"
        << std::endl;

    std::cout << "Click Record on Push to Talk"
              << std::endl;

    const int result = application.run();

    assert(result == 0);
    assert(completed == 1);
    assert(!dialog);

    std::cout
        << "ALL ACTIVE CANCELLATION TESTS PASSED"
        << std::endl;

    return 0;
}
