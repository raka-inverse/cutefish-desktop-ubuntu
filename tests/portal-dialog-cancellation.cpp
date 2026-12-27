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
            ++acquired;
            return true;
        },

        [&] {
            ++released;
        },

        [&](std::optional<Batch> batch) {
            ++completed;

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

    application.loop().post([&] {
        dialog->cancel();

        assert(!dialog->active());
        assert(completed == 1);

        std::cout
            << "PASS: external cancellation"
            << std::endl;

        dialog->cancel();
        dialog->cancel();

        assert(completed == 1);

        std::cout
            << "PASS: repeated cancellation ignored"
            << std::endl;

        application.loop().post([&] {
            dialog.reset();

            assert(completed == 1);
            assert(acquired == 0);
            assert(released == 0);

            std::cout
                << "PASS: destruction after cancellation"
                << std::endl;

            application.quit();
        });
    });

    const int result = application.run();

    assert(result == 0);
    assert(completed == 1);
    assert(!dialog);

    std::cout
        << "ALL DIALOG CANCELLATION TESTS PASSED"
        << std::endl;

    return 0;
}
