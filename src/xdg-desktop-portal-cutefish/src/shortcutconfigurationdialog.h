// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "shortcutrecordinginterface.h"
#include "shortcutconfigurationcontroller.h"
#include "shortcutconfigurationlist.h"
#include "shortcutrecorderview.h"

#include "base/event_loop.h"
#include "base/i18n.h"
#include "base/timer.h"

#include "ui/dialog_window.h"
#include "ui/label.h"
#include "ui/layout.h"
#include "ui/window.h"

#include <chrono>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

class ShortcutConfigurationDialog final
    : public std::enable_shared_from_this<
          ShortcutConfigurationDialog>
{
public:
    using Controller = ShortcutConfigurationController;
    using Draft = Controller::Draft;
    using Batch = Controller::Batch;
    using Status = Controller::Status;
    using Connection = Controller::Connection;
    using List = ShortcutConfigurationList;

    using Completion =
        std::function<void(std::optional<Batch>)>;

    using BeginRecording = std::function<bool()>;
    using EndRecording = std::function<void()>;

    ShortcutConfigurationDialog(
        Connection *bus,
        cutefish::base::EventLoop *loop)
        : m_controller(bus)
        , m_timer(loop)
    {
        m_timer.setSingleShot(true);
    }

    ~ShortcutConfigurationDialog()
    {
        m_done = true;
        m_timer.stop();
        stopRecording();
        m_controller.cancel();

        if (m_dialog && m_dialog->window()) {
            m_dialog->onClosed = {};
            m_dialog->window()->onActiveChanged = {};
            m_dialog->close();
        }
    }

    ShortcutConfigurationDialog(
        const ShortcutConfigurationDialog &) = delete;

    ShortcutConfigurationDialog &operator=(
        const ShortcutConfigurationDialog &) = delete;

    bool show(const std::string &owner,
              const std::string &applicationName,
              Draft::Entries entries,
              BeginRecording beginRecording,
              EndRecording endRecording,
              Completion completion)
    {
        Draft draft;

        if (!draft.begin(std::move(entries)))
            return false;

        return showPrepared(
            owner,
            applicationName,
            std::move(draft),
            std::move(beginRecording),
            std::move(endRecording),
            std::move(completion));
    }

    bool showPreparedAsync(const std::string &owner,
                           const std::string &applicationName,
                           Draft draft,
                           std::shared_ptr<ShortcutRecordingInterface> recording,
                           Completion completion)
    {
        if (!recording || m_started || m_done)
            return false;
        m_async = std::move(recording);
        m_owner = owner;
        if (showPrepared(owner, applicationName, std::move(draft),
                         [] { return false; }, [] {}, std::move(completion)))
            return true;
        m_async.reset();
        return false;
    }

    bool showPrepared(const std::string &owner,
              const std::string &applicationName,
              Draft draft,
              BeginRecording beginRecording,
              EndRecording endRecording,
              Completion completion)
    {
        using namespace cutefish::ui;
        using cutefish::i18n::tr;

        if (m_started || m_done ||
            weak_from_this().expired() ||
            !completion ||
            !beginRecording ||
            !endRecording ||
            !ShortcutPresentation::validText(
                applicationName, 255))
            return false;

        if (!m_controller.beginPrepared(
                    owner, std::move(draft)))
            return false;

        m_beginRecording = std::move(beginRecording);
        m_endRecording = std::move(endRecording);
        m_completion = std::move(completion);

        m_started = true;

        m_dialog = std::make_unique<DialogWindow>(
            nullptr,
            tr("Global Keyboard Shortcuts"),
            520);

        LayoutHints fullWidth{};
        fullWidth.fillWidth = true;

        auto *column = m_dialog->setContent<Column>();

        column->setSpacing(14);

        auto *title = column->addChild<Label>(
            applicationName);

        title->setFontSize(21);
        title->setWrap(true);
        title->setLayoutHints(fullWidth);

        auto *description = column->addChild<Label>(
            tr("Choose keyboard shortcuts for "
               "the following actions."));

        description->setWrap(true);
        description->setLayoutHints(fullWidth);

        m_list = column->addChild<List>();

        m_list->setLayoutHints(fullWidth);

        if (!m_list->initialize(
                m_controller.draft(),
                {tr("Record"),
                 tr("Change"),
                 tr("Not assigned")})) {
            m_controller.cancel();
            m_completion = {};
            m_done = true;
            return false;
        }

        m_field = column->addChild<RecorderField>();
        m_field->setLayoutHints(fullWidth);

        m_status = column->addChild<Label>(
            tr("Assign all shortcuts to continue."));

        m_status->setWrap(true);
        m_status->setLayoutHints(fullWidth);

        auto *buttons = column->addChild<Row>();

        buttons->setSpacing(10);
        buttons->setLayoutHints(fullWidth);

        auto *cancel = buttons->addChild<DialogButton>(
            tr("Cancel"));

        m_confirm = buttons->addChild<DialogButton>(
            tr("Continue"), true);

        const auto weak = weak_from_this();

        m_list->onRecord = [weak](std::size_t index) {
            if (auto self = weak.lock())
                self->startRecording(index);
        };

        m_field->onCaptured =
            [weak](ShortcutRecorder::Combination value) {
                if (auto self = weak.lock())
                    self->captured(value);
            };

        m_field->onCancelled = [weak] {
            if (auto self = weak.lock())
                self->recordingCancelled();
        };

        m_field->onInvalid = [weak] {
            if (auto self = weak.lock()) {
                if (!self->m_done)
                    self->m_status->setText(
                        tr("Unsupported keyboard input."));
            }
        };

        m_timer.onTimeout = [weak] {
            if (auto self = weak.lock()) {
                if (self->m_done)
                    return;

                if (self->m_transition) {
                    self->cancel();
                    return;
                }
                self->m_field->cancelRecording();

                self->m_status->setText(
                    tr("Recording timed out."));
            }
        };

        m_dialog->window()->onActiveChanged = [weak] {
            if (auto self = weak.lock()) {
                if (self->m_done ||
                    !self->m_dialog->window())
                    return;

                if (self->m_transition && !self->m_dialog->window()->isActive()) {
                    self->cancel();
                    return;
                }
                if (!self->m_dialog->window()->isActive() &&
                    self->m_field->recording())
                    self->m_field->cancelRecording();
            }
        };

        m_confirm->onClicked = [weak] {
            if (auto self = weak.lock())
                self->accept();
        };

        cancel->onClicked = [weak] {
            if (auto self = weak.lock())
                self->cancel();
        };

        m_dialog->onClosed = [weak] {
            if (auto self = weak.lock())
                self->finish(std::nullopt);
        };

        refresh();

        m_dialog->show();

        return true;
    }

    void cancel()
    {
        if (!m_done && m_started)
            finish(std::nullopt);
    }

    bool active() const
    {
        return m_started && !m_done;
    }

    bool busy() const
    {
        return active() &&
               (m_transition || m_recording || m_controller.busy());
    }

private:
    class RecorderField final
        : public ShortcutRecorderView
    {
    public:
        cutefish::ui::SizeF sizeHint() const override
        {
            return {400, 8};
        }
    };

    void refresh()
    {
        if (!active())
            return;

        m_list->refresh(
            m_controller.draft(), busy());

        m_confirm->setEnabled(
            !busy() && m_controller.build().has_value());
    }

    void startRecording(std::size_t index)
    {
        using cutefish::i18n::tr;

        if (!active() || busy() ||
            !m_controller.draft().entry(index))
            return;

        if (m_async) {
            m_transition = true;
            const auto ticket = ++m_ticket;
            m_timer.start(std::chrono::seconds(5));
            m_status->setText(tr("Preparing keyboard recording..."));
            refresh();
            const auto weak = weak_from_this();
            const bool queued = m_async->start(m_owner, [weak, ticket, index](bool ok) {
                auto self = weak.lock();
                if (!self || !self->active() || ticket != self->m_ticket ||
                    !self->m_transition)
                    return;
                self->m_timer.stop();
                self->m_transition = false;
                if (!ok || !self->m_dialog->window() ||
                    !self->m_dialog->window()->isActive()) {
                    self->cancel();
                    return;
                }
                self->beginCapture(index);
            });
            if (!queued)
                cancel();
            return;
        }

        if (!m_beginRecording()) {
            m_status->setText(
                tr("Unable to start shortcut recording."));
            return;
        }

        beginCapture(index);
    }

    void beginCapture(std::size_t index)
    {
        using cutefish::i18n::tr;
        m_recording = true;
        m_selected = index;

        if (!m_field->startRecording() ||
            !m_field->hasFocus()) {
            m_field->resetRecording();
            stopRecording();

            m_status->setText(
                tr("Unable to acquire keyboard focus."));

            refresh();
            return;
        }

        m_timer.start(std::chrono::seconds(15));

        m_status->setText(
            tr("Press a shortcut. Press Escape to cancel."));

        refresh();
    }

    void stopRecording()
    {
        m_timer.stop();
        m_selected.reset();

        if (m_async) {
            ++m_ticket;
            m_recording = false;
            m_transition = false;
            m_async->cancel();
            return;
        }

        if (!m_recording)
            return;

        m_recording = false;

        if (m_endRecording)
            m_endRecording();
    }

    void recordingCancelled()
    {
        if (!active())
            return;

        stopRecording();

        m_status->setText(
            cutefish::i18n::tr("Recording cancelled."));

        refresh();
    }

    void captured(ShortcutRecorder::Combination value)
    {
        using cutefish::i18n::tr;

        if (!active() || !m_selected)
            return;

        const auto index = *m_selected;
        if (m_async) {
            m_timer.stop();
            m_recording = false;
            m_selected.reset();
            m_transition = true;
            const auto ticket = ++m_ticket;
            m_timer.start(std::chrono::seconds(5));
            m_status->setText(tr("Finishing keyboard recording..."));
            refresh();
            const auto weak = weak_from_this();
            const bool queued = m_async->stop([weak, ticket, index, value](bool ok) {
                auto self = weak.lock();
                if (!self || !self->active() || ticket != self->m_ticket ||
                    !self->m_transition)
                    return;
                self->m_timer.stop();
                self->m_transition = false;
                if (!ok) {
                    self->cancel();
                    return;
                }
                self->validateCaptured(index, value);
            });
            if (!queued)
                cancel();
            return;
        }

        stopRecording();
        validateCaptured(index, value);
    }

    void validateCaptured(std::size_t index, ShortcutRecorder::Combination value)
    {
        using cutefish::i18n::tr;

        const auto weak = weak_from_this();

        m_status->setText(
            tr("Validating shortcut..."));

        const bool queued = m_controller.validate(
            index,
            value.keycode,
            value.modifiers,
            [weak](Status status) {
                if (auto self = weak.lock())
                    self->validated(status);
            });

        if (!queued)
            m_status->setText(
                tr("Unable to validate shortcut."));

        refresh();
    }

    void validated(Status status)
    {
        using cutefish::i18n::tr;

        if (!active())
            return;

        switch (status) {
        case Status::Assigned:
            m_status->setText(
                tr("Shortcut assigned."));
            break;

        case Status::Conflict:
            m_status->setText(
                tr("This shortcut is already assigned."));
            break;

        case Status::Rejected:
            m_status->setText(
                tr("This shortcut is unavailable."));
            break;
        }

        refresh();
    }

    void accept()
    {
        if (!active() || busy())
            return;

        auto batch = m_controller.build();

        if (!batch)
            return;

        finish(std::move(batch));
    }

    void finish(std::optional<Batch> batch)
    {
        if (m_done)
            return;

        const auto keepAlive = weak_from_this().lock();

        m_done = true;

        stopRecording();
        m_controller.cancel();

        auto callback = std::move(m_completion);

        if (m_dialog && m_dialog->window()) {
            m_dialog->onClosed = {};
            m_dialog->window()->onActiveChanged = {};
            m_dialog->close();
        }

        if (callback)
            callback(std::move(batch));
    }

    Controller m_controller;
    cutefish::base::Timer m_timer;

    std::unique_ptr<cutefish::ui::DialogWindow> m_dialog;

    List *m_list = nullptr;
    RecorderField *m_field = nullptr;

    cutefish::ui::Label *m_status = nullptr;
    cutefish::ui::DialogButton *m_confirm = nullptr;

    BeginRecording m_beginRecording;
    EndRecording m_endRecording;
    Completion m_completion;

    std::optional<std::size_t> m_selected;

    std::shared_ptr<ShortcutRecordingInterface> m_async;
    std::string m_owner;
    uint64_t m_ticket = 0;
    bool m_transition = false;
    bool m_started = false;
    bool m_done = false;
    bool m_recording = false;
};
