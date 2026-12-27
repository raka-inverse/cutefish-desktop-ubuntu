// SPDX-License-Identifier: BSD-3-Clause

#include "shortcutrecorderview.h"
#include "recordingcontroller.h"
#include "ui/window.h"

#include "ui/application.h"
#include "ui/dialog_window.h"
#include "ui/event.h"
#include "ui/label.h"
#include "ui/layout.h"
#include "ui/view.h"

#include <iostream>
#include <string>

using namespace cutefish::ui;

class RecorderField final : public ShortcutRecorderView
{
public:
    SizeF sizeHint() const override
    {
        return {360, 12};
    }
};

static std::string keyName(uint32_t code)
{
    switch (code) {
    case KEY_SPACE: return "Space";
    case KEY_ENTER: return "Enter";
    case KEY_TAB: return "Tab";
    case KEY_ESC: return "Esc";
    case KEY_BACKSPACE: return "Backspace";
    case KEY_M: return "M";
    case KEY_N: return "N";
    case KEY_A: return "A";
    case KEY_B: return "B";
    case KEY_C: return "C";
    case KEY_D: return "D";
    case KEY_F: return "F";
    case KEY_P: return "P";
    case KEY_T: return "T";
    case KEY_V: return "V";
    case KEY_X: return "X";
    case KEY_Z: return "Z";
    case KEY_0: return "0";
    default:
        break;
    }

    if (code >= KEY_1 && code <= KEY_9)
        return std::to_string(code - KEY_1 + 1);

    if (code >= KEY_F1 && code <= KEY_F10)
        return "F" + std::to_string(code - KEY_F1 + 1);

    if (code == KEY_F11)
        return "F11";

    if (code == KEY_F12)
        return "F12";

    return "Key " + std::to_string(code);
}

static std::string preview(uint32_t code, uint32_t modifiers)
{
    std::string result;

    const auto append = [&result](const std::string &part) {
        if (!result.empty())
            result += " + ";

        result += part;
    };

    if (modifiers & ControlModifier)
        append("Ctrl");

    if (modifiers & AltModifier)
        append("Alt");

    if (modifiers & ShiftModifier)
        append("Shift");

    if (modifiers & SuperModifier)
        append("Meta");

    append(keyName(code));

    return result;
}

int main(int argc, char **argv)
{
    Application application(argc, argv);

    application.setApplicationId(
        "org.cutefish.ShortcutRecorderTest");

    RecordingController controller(&application.loop());

    DialogWindow dialog(
        nullptr,
        "Global Keyboard Shortcuts",
        460);

    auto *column = dialog.setContent<Column>();

    column->setSpacing(12);

    LayoutHints fullWidth{};
    fullWidth.fillWidth = true;

    auto *app = column->addChild<Label>(
        "Discord");

    app->setFontSize(20);
    app->setLayoutHints(fullWidth);

    auto *action = column->addChild<Label>(
        "Toggle Mute");

    action->setFontSize(15);
    action->setLayoutHints(fullWidth);

    auto *description = column->addChild<Label>(
        "Choose a keyboard shortcut for this action.");

    description->setWrap(true);
    description->setLayoutHints(fullWidth);

    auto *value = column->addChild<Label>(
        "Not assigned");

    value->setFontSize(20);
    value->setLayoutHints(fullWidth);

    auto *field = column->addChild<RecorderField>();

    field->setLayoutHints(fullWidth);

    auto *status = column->addChild<Label>(
        "Local test. No shortcuts will be registered.");

    status->setWrap(true);
    status->setLayoutHints(fullWidth);

    auto *buttons = column->addChild<Row>();

    buttons->setSpacing(8);
    buttons->setLayoutHints(fullWidth);

    auto *record = buttons->addChild<DialogButton>(
        "Record Shortcut", true);

    auto *cancel = buttons->addChild<DialogButton>(
        "Cancel");

    auto *close = buttons->addChild<DialogButton>(
        "Close");

    field->onCaptured =
        [value, status, &controller](ShortcutRecorder::Combination combination) {
            controller.stop();
            const auto text = preview(
                combination.keycode,
                combination.modifiers);

            value->setText(text);

            status->setText(
                "Shortcut captured. Click Record Shortcut to try again.");

            std::cout
                << "CAPTURED keycode=" << combination.keycode
                << " modifiers=" << combination.modifiers
                << " preview=" << text
                << std::endl;
        };

    field->onCancelled = [status, &controller] {
        controller.stop();
        status->setText("Recording cancelled.");

        std::cout << "CANCELLED" << std::endl;
    };

    field->onInvalid = [status] {
        status->setText(
            "Unsupported input. Try another shortcut.");

        std::cout << "INVALID INPUT" << std::endl;
    };

    record->onClicked = [field, status, &controller] {
        if (field->recording())
            return;

        if (!controller.start()) {
            status->setText(
                "Cannot acquire keyboard shortcut inhibition.");
            return;
        }

        if (!field->startRecording()) {
            controller.stop();
            status->setText("Cannot start recording.");
            return;
        }

        if (!field->hasFocus()) {
            controller.stop();
            field->resetRecording();

            status->setText(
                "Recorder could not acquire keyboard focus.");

            std::cout << "FAIL: keyboard focus" << std::endl;
            return;
        }

        status->setText(
            "Press a shortcut now. Press Escape to cancel.");

        std::cout << "RECORDING" << std::endl;
        std::cout << "PASS: keyboard focus acquired"
                  << std::endl;
    };

    cancel->onClicked = [field, status] {
        field->cancelRecording();
        status->setText("Recording cancelled.");
    };

    close->onClicked = [&dialog, &controller] {
        controller.stop();
        dialog.close();
    };

    dialog.onClosed = [&application, &controller] {
        controller.stop();
        controller.onTimeout = {};
        std::cout << "GUI CLOSED" << std::endl;
        application.quit();
    };

    std::cout << "Starting native recorder GUI"
              << std::endl;

    controller.onTimeout = [field, status] {
        field->cancelRecording();

        status->setText(
            "Recording timed out after 15 seconds.");
    };

    auto *nativeWindow = dialog.window();

    nativeWindow->onActiveChanged =
        [nativeWindow, field, status, &controller] {
            if (!nativeWindow->isActive() &&
                controller.active()) {
                controller.stop();

                field->cancelRecording();

                status->setText(
                    "Recording stopped because focus was lost.");

                std::cout << "FOCUS LOST"
                          << std::endl;
            }
        };

    dialog.show();

    return application.run();
}
