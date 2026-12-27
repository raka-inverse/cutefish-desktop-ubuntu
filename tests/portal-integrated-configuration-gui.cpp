// SPDX-License-Identifier: BSD-3-Clause

#include "shortcutconfigurationcontroller.h"
#include "shortcutconfigurationlist.h"
#include "shortcutrecorderview.h"

#include "base/timer.h"

#include "ui/application.h"
#include "ui/dialog_window.h"
#include "ui/label.h"
#include "ui/layout.h"
#include "ui/window.h"

#include <chrono>
#include <iostream>
#include <optional>
#include <string>

using namespace cutefish;
using namespace cutefish::ui;

using Controller = ShortcutConfigurationController;
using Status = Controller::Status;
using List = ShortcutConfigurationList;

class RecorderField final : public ShortcutRecorderView
{
public:
    SizeF sizeHint() const override
    {
        return {400, 8};
    }
};

int main(int argc, char **argv)
{
    if (argc != 2)
        return 1;

    const std::string owner = argv[1];

    Application application(argc, argv);

    application.setApplicationId(
        "org.cutefish.IntegratedShortcutTest");

    auto *bus = application.sessionBus();

    if (!bus)
        return 1;

    Controller controller(bus);

    if (!controller.begin(owner, {
            {"mute", "Toggle Mute", std::nullopt},
            {"ptt", "Push to Talk", std::nullopt}
        }))
        return 1;

    std::optional<std::size_t> selected;

    base::Timer timer(&application.loop());

    timer.setSingleShot(true);

    DialogWindow dialog(
        nullptr,
        "Global Keyboard Shortcuts",
        520);

    LayoutHints fullWidth{};
    fullWidth.fillWidth = true;

    auto *column = dialog.setContent<Column>();

    column->setSpacing(14);

    auto *title = column->addChild<Label>("Discord");

    title->setFontSize(21);
    title->setLayoutHints(fullWidth);

    auto *description = column->addChild<Label>(
        "Choose keyboard shortcuts for the following actions.");

    description->setWrap(true);
    description->setLayoutHints(fullWidth);

    auto *list = column->addChild<List>();

    list->setLayoutHints(fullWidth);

    if (!list->initialize(
            controller.draft(),
            {"Record", "Change", "Not assigned"}))
        return 1;

    auto *field = column->addChild<RecorderField>();

    field->setLayoutHints(fullWidth);

    auto *status = column->addChild<Label>(
        "Assign both shortcuts to continue.");

    status->setWrap(true);
    status->setLayoutHints(fullWidth);

    auto *notice = column->addChild<Label>(
        "Isolated D-Bus test. No global shortcuts will be registered.");

    notice->setFontSize(12);
    notice->setWrap(true);
    notice->setLayoutHints(fullWidth);

    auto *buttons = column->addChild<Row>();

    buttons->setSpacing(10);
    buttons->setLayoutHints(fullWidth);

    auto *cancel = buttons->addChild<DialogButton>(
        "Cancel");

    auto *confirm = buttons->addChild<DialogButton>(
        "Continue", true);

    const auto refresh = [&] {
        if (!controller.active())
            return;

        const bool busy =
            field->recording() || controller.busy();

        list->refresh(controller.draft(), busy);

        confirm->setEnabled(
            !busy && controller.build().has_value());
    };

    list->onRecord = [&](std::size_t index) {
        if (!controller.active() ||
            controller.busy() ||
            field->recording())
            return;

        const auto *entry =
                controller.draft().entry(index);

        if (!entry)
            return;

        selected = index;

        if (!field->startRecording() ||
            !field->hasFocus()) {
            field->resetRecording();
            selected.reset();

            status->setText(
                "Unable to acquire keyboard focus.");

            refresh();
            return;
        }

        timer.start(std::chrono::seconds(15));

        status->setText(
            "Press a shortcut for " +
            entry->description +
            ". Press Escape to cancel.");

        std::cout << "RECORDING: "
                  << entry->description << std::endl;

        refresh();
    };

    field->onCaptured =
        [&](ShortcutRecorder::Combination combination) {
            timer.stop();

            const auto index = selected;

            selected.reset();

            if (!index || !controller.active()) {
                refresh();
                return;
            }

            status->setText("Validating shortcut...");

            std::cout << "VALIDATING keycode="
                      << combination.keycode
                      << " modifiers="
                      << combination.modifiers
                      << std::endl;

            const bool queued = controller.validate(
                *index,
                combination.keycode,
                combination.modifiers,
                [&, index](Status result) {
                    switch (result) {
                    case Status::Assigned: {
                        const auto *assignment =
                            controller.draft().assignment(*index);

                        if (assignment) {
                            status->setText(
                                "Assigned " + assignment->label);

                            std::cout << "ASSIGNED: "
                                      << assignment->label
                                      << std::endl;
                        }
                        break;
                    }

                    case Status::Conflict:
                        status->setText(
                            "This shortcut is already assigned.");

                        std::cout << "CONFLICT"
                                  << std::endl;
                        break;

                    case Status::Rejected:
                        status->setText(
                            "Shortcut unavailable or validation failed.");

                        std::cout << "REJECTED"
                                  << std::endl;
                        break;
                    }

                    refresh();
                });

            if (!queued) {
                status->setText(
                    "Unable to start shortcut validation.");

                std::cout << "VALIDATION NOT QUEUED"
                          << std::endl;
            }

            refresh();
        };

    field->onCancelled = [&] {
        timer.stop();
        selected.reset();

        status->setText("Recording cancelled.");

        std::cout << "RECORDING CANCELLED"
                  << std::endl;

        refresh();
    };

    field->onInvalid = [status] {
        status->setText(
            "Invalid keyboard input. Try another shortcut.");
    };

    timer.onTimeout = [&] {
        field->cancelRecording();

        status->setText("Recording timed out.");

        std::cout << "RECORDING TIMEOUT"
                  << std::endl;
    };

    auto *window = dialog.window();

    window->onActiveChanged = [&, window] {
        if (!window->isActive() && field->recording())
            field->cancelRecording();
    };

    confirm->onClicked = [&] {
        if (field->recording() || controller.busy())
            return;

        const auto batch = controller.build();

        if (!batch) {
            status->setText(
                "Complete all shortcut assignments.");
            return;
        }

        std::cout << "\n=== APPROVAL PREVIEW ===\n"
                  << batch->summary()
                  << "\n=== END PREVIEW ===\n"
                  << std::endl;

        std::cout << "PASS: integrated approval batch"
                  << std::endl;

        status->setText(
            "All shortcuts validated successfully.");
    };

    cancel->onClicked = [&] {
        dialog.close();
    };

    dialog.onClosed = [&] {
        timer.stop();
        controller.cancel();
        selected.reset();

        std::cout << "PASS: integrated dialog cleanup"
                  << std::endl;

        application.quit();
    };

    refresh();

    std::cout << "PASS: integrated GUI initialized"
              << std::endl;

    dialog.show();

    return application.run();
}
