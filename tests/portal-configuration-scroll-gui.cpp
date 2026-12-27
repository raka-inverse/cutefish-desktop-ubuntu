// SPDX-License-Identifier: BSD-3-Clause

#include "shortcutconfigurationdraft.h"
#include "shortcutrecorderview.h"
#include "recordingcontroller.h"

#include "ui/application.h"
#include "ui/dialog_window.h"
#include "ui/event.h"
#include "ui/label.h"
#include "ui/layout.h"
#include "ui/view.h"
#include "ui/scroll_view.h"
#include "ui/window.h"

#include <array>
#include <iostream>
#include <optional>
#include <string>

using namespace cutefish::ui;

using Draft = ShortcutConfigurationDraft;
using Result = Draft::Result;

class ShortcutScrollView final : public ScrollView
{
public:
    SizeF sizeHint() const override
    {
        return {440, 240};
    }

    double heightForWidth(double) const override
    {
        return 240;
    }
};

class RecorderField final : public ShortcutRecorderView
{
public:
    SizeF sizeHint() const override
    {
        return {400, 8};
    }
};

static std::optional<Result> simulatedValidation(
        uint32_t code, uint32_t modifiers)
{
    if (code == KEY_M && modifiers == 3)
        return Result{
            50, 3,
            "Ctrl + Shift + M",
            "v1:50:3:109:pc:Ctrl + Shift + M"
        };

    if (code == KEY_SPACE && modifiers == 2)
        return Result{
            57, 2,
            "Ctrl + Space",
            "v1:57:2:32:pc:Ctrl + Space"
        };

    if (code == KEY_D && modifiers == 3)
        return Result{
            32, 3,
            "Ctrl + Shift + D",
            "v1:32:3:100:pc:Ctrl + Shift + D"
        };

    if (code == KEY_N && modifiers == 3)
        return Result{
            49, 3,
            "Ctrl + Shift + N",
            "v1:49:3:110:pc:Ctrl + Shift + N"
        };

    if (code == KEY_M && modifiers == 8)
        return Result{
            50, 8,
            "Command + M",
            "v1:50:8:109:command:Command + M"
        };

    if (code == KEY_1 && modifiers == 4)
        return Result{
            2, 4,
            "Alt + 1",
            "v1:2:4:49:pc:Alt + 1"
        };

    if (code >= KEY_F1 && code <= KEY_F5 &&
        modifiers == 3) {
        const auto number = code - KEY_F1 + 1;

        const std::string label =
            "Ctrl + Shift + F" + std::to_string(number);

        const auto keysym = 65470u + number - 1;

        return Result{
            code,
            modifiers,
            label,
            "v1:" + std::to_string(code) +
            ":3:" + std::to_string(keysym) +
            ":pc:" + label
        };
    }

    return std::nullopt;
}

int main(int argc, char **argv)
{
    Application application(argc, argv);

    application.setApplicationId(
        "org.cutefish.ShortcutConfigurationTest");

    Draft draft;

    if (!draft.begin({
            {"mute", "Toggle Mute",
             std::string("CTRL+SHIFT+m")},
            {"ptt", "Push to Talk", std::nullopt},
            {"deafen", "Toggle Deafen",
             std::string("CTRL+SHIFT+d")},
            {"overlay", "Toggle Overlay", std::nullopt},
            {"stream", "Toggle Streaming", std::nullopt},
            {"camera", "Toggle Camera", std::nullopt},
            {"soundboard", "Open Soundboard", std::nullopt},
            {"disconnect", "Disconnect Voice", std::nullopt}
        }))
        return 1;


    if (!draft.assign(0, *simulatedValidation(KEY_M, 3)) ||
        !draft.assign(2, *simulatedValidation(KEY_D, 3)))
        return 1;

    for (std::size_t i = 3; i < draft.size(); ++i) {
        const auto result = simulatedValidation(
            KEY_F1 + static_cast<uint32_t>(i - 3), 3);

        if (!result || !draft.assign(i, *result))
            return 1;
    }

    RecordingController controller(&application.loop());

    std::optional<std::size_t> selected;

    DialogWindow dialog(
        nullptr,
        "Global Keyboard Shortcuts",
        520);

    auto *column = dialog.setContent<Column>();

    column->setSpacing(14);

    LayoutHints fullWidth{};
    fullWidth.fillWidth = true;

    auto *app = column->addChild<Label>("Discord");

    app->setFontSize(21);
    app->setLayoutHints(fullWidth);

    auto *description = column->addChild<Label>(
        "Configure keyboard shortcuts for Discord. "
        "These shortcuts can be used while another "
        "application is active.");

    description->setWrap(true);
    description->setLayoutHints(fullWidth);

    auto *scroll = column->addChild<ShortcutScrollView>();

    scroll->setLayoutHints(fullWidth);
    scroll->setScrollDirections(false, true);
    scroll->setElastic(true);
    scroll->setCornerRadius(12);

    scroll->setVerticalBarPolicy(
        ScrollView::BarPolicy::AsNeeded);

    auto *shortcutList = scroll->setContent<Column>();

    shortcutList->setSpacing(16);

    std::array<Label *, 8> labels{};
    std::array<DialogButton *, 8> recordButtons{};

    for (std::size_t i = 0; i < draft.size(); ++i) {
        auto *row = shortcutList->addChild<Row>();

        row->setSpacing(12);
        row->setLayoutHints(fullWidth);

        auto *details = row->addChild<Column>();

        details->setSpacing(4);
        details->setLayoutHints(fullWidth);

        auto *title = details->addChild<Label>(
            draft.entry(i)->description);

        title->setFontSize(15);
        title->setLayoutHints(fullWidth);

        labels[i] = details->addChild<Label>();

        labels[i]->setFontSize(13);
        labels[i]->setLayoutHints(fullWidth);

        recordButtons[i] =
            row->addChild<DialogButton>("Record");
    }

    auto *field = column->addChild<RecorderField>();

    field->setLayoutHints(fullWidth);

    auto *status = column->addChild<Label>(
        "8 shortcuts. Assign a shortcut to Push to Talk.");

    status->setWrap(true);
    status->setLayoutHints(fullWidth);

    auto *notice = column->addChild<Label>(
        "Local preview only. No shortcuts will be registered.");

    notice->setFontSize(12);
    notice->setWrap(true);
    notice->setLayoutHints(fullWidth);

    auto *actions = column->addChild<Row>();

    actions->setSpacing(10);
    actions->setLayoutHints(fullWidth);

    auto *cancel =
        actions->addChild<DialogButton>("Cancel");

    auto *confirm =
        actions->addChild<DialogButton>("Continue", true);

    const auto refresh = [&] {
        for (std::size_t i = 0; i < draft.size(); ++i) {
            const auto *value = draft.assignment(i);

            labels[i]->setText(
                value ? value->label : "Not assigned");

            recordButtons[i]->setText(
                value ? "Change" : "Record");

            recordButtons[i]->setEnabled(
                !controller.active());
        }

        confirm->setEnabled(
            draft.build().has_value() &&
            !controller.active());
    };

    field->onCaptured =
        [&](ShortcutRecorder::Combination combination) {
            controller.stop();

            const auto index = selected;
            selected.reset();

            if (!index) {
                refresh();
                return;
            }

            const auto result = simulatedValidation(
                combination.keycode,
                combination.modifiers);

            if (!result) {
                status->setText(
                    "This combination is unavailable "
                    "in the local test.");

                std::cout << "UNSUPPORTED TEST COMBINATION"
                          << std::endl;

                refresh();
                return;
            }

            if (!draft.assign(*index, *result)) {
                status->setText(
                    "This shortcut is already assigned "
                    "to another action.");

                std::cout << "CONFLICT: "
                          << result->label << std::endl;

                refresh();
                return;
            }

            std::cout << "ASSIGNED: "
                      << draft.entry(*index)->description
                      << " = " << result->label
                      << std::endl;

            status->setText(
                draft.complete()
                    ? "All shortcuts are assigned."
                    : "Assign the remaining shortcuts.");

            refresh();
        };

    field->onCancelled = [&] {
        controller.stop();
        selected.reset();

        status->setText("Recording cancelled.");

        refresh();

        std::cout << "RECORDING CANCELLED" << std::endl;
    };

    field->onInvalid = [status] {
        status->setText(
            "Unsupported keyboard input. Try again.");
    };

    for (std::size_t i = 0; i < draft.size(); ++i) {
        recordButtons[i]->onClicked = [&, i] {
            if (controller.active())
                return;

            if (!controller.start()) {
                status->setText(
                    "Cannot acquire shortcut inhibition.");
                return;
            }

            selected = i;

            if (!field->startRecording() ||
                !field->hasFocus()) {
                controller.stop();
                field->resetRecording();
                selected.reset();

                status->setText(
                    "Cannot acquire keyboard focus.");

                refresh();
                return;
            }

            refresh();

            status->setText(
                "Press a shortcut for " +
                draft.entry(i)->description +
                ". Press Escape to cancel.");

            std::cout << "RECORDING: "
                      << draft.entry(i)->description
                      << std::endl;
        };
    }

    controller.onTimeout = [&] {
        field->cancelRecording();

        status->setText(
            "Recording timed out after 15 seconds.");

        refresh();
    };

    auto *window = dialog.window();

    window->onActiveChanged = [&, window] {
        if (!window->isActive() &&
            controller.active()) {
            controller.stop();

            field->cancelRecording();

            status->setText(
                "Recording stopped because focus was lost.");

            refresh();

            std::cout << "FOCUS LOST" << std::endl;
        }
    };

    confirm->onClicked = [&] {
        if (controller.active())
            return;

        const auto batch = draft.build();

        if (!batch) {
            status->setText(
                "Complete all shortcuts before continuing.");
            return;
        }

        std::cout << "\n=== APPROVAL PREVIEW ===\n"
                  << batch->summary()
                  << "\n=== END PREVIEW ===\n"
                  << std::endl;

        status->setText(
            "Configuration validated. Preview printed "
            "in the terminal.");

        std::cout << "PASS: approval batch generated"
                  << std::endl;
    };

    cancel->onClicked = [&] {
        controller.stop();
        draft.cancel();

        std::cout << "CONFIGURATION CANCELLED"
                  << std::endl;

        dialog.close();
    };

    dialog.onClosed = [&] {
        controller.stop();
        controller.onTimeout = {};

        application.quit();
    };

    refresh();

    std::cout << "Starting configuration GUI"
              << std::endl;

    dialog.show();

    return application.run();
}
