// SPDX-License-Identifier: BSD-3-Clause
#pragma once
#include "shortcutconfigurationprovider.h"
#include "shortcutconfigurationdialog.h"
#include "shortcutrecordinginterface.h"
#include <memory>
#include <utility>

class NativeShortcutConfigurationProvider final : public ShortcutConfigurationProvider
{
public:
    using Dialog = ShortcutConfigurationDialog;
    NativeShortcutConfigurationProvider(cutefish::base::dbus::Connection *bus,
            cutefish::base::EventLoop *loop,
            std::shared_ptr<ShortcutRecordingInterface> recorder)
        : m_bus(bus), m_loop(loop), m_recorder(std::move(recorder)) {}

    NativeShortcutConfigurationProvider(const NativeShortcutConfigurationProvider &) = delete;
    NativeShortcutConfigurationProvider &operator=(const NativeShortcutConfigurationProvider &) = delete;

    bool show(const std::string &owner, const std::string &appId,
              Draft draft, Completion completion) override
    {
        if (m_dialog || !m_bus || !m_loop || !m_recorder || !completion ||
            owner.empty() || owner.front() != ':' || !draft.active() ||
            cutefish::base::EventLoop::current() != m_loop)
            return false;
        auto dialog = std::make_shared<Dialog>(m_bus, m_loop);
        m_dialog = dialog;
        return dialog->showPreparedAsync(owner, appId.empty() ? "Application" : appId,
                    std::move(draft), m_recorder, std::move(completion));
    }

    void cancel() override
    {
        const auto dialog = m_dialog;
        if (dialog)
            dialog->cancel();
    }

    bool active() const { return m_dialog && m_dialog->active(); }
    bool busy() const { return m_dialog && m_dialog->busy(); }

private:
    cutefish::base::dbus::Connection *m_bus;
    cutefish::base::EventLoop *m_loop;
    std::shared_ptr<ShortcutRecordingInterface> m_recorder;
    std::shared_ptr<Dialog> m_dialog;
};
