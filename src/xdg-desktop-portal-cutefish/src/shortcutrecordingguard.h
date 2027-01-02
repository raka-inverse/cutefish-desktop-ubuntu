// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "shortcutinhibition.h"
#include "shortcutinhibitionbus.h"

#include <memory>
#include <string>

template<typename Transport>
class BasicShortcutRecordingGuard
{
public:
    using Inhibition = ShortcutInhibition;

    BasicShortcutRecordingGuard() = default;

    ~BasicShortcutRecordingGuard()
    {
        stop();
    }

    BasicShortcutRecordingGuard(
        const BasicShortcutRecordingGuard &) = delete;

    BasicShortcutRecordingGuard &operator=(
        const BasicShortcutRecordingGuard &) = delete;

    bool start(const std::string &expectedOwner)
    {
        if (m_guard ||
            expectedOwner.empty() ||
            expectedOwner.front() != ':')
            return false;

        if (!m_bus.connect())
            return false;

        const auto owner = m_bus.compositorOwner();

        if (owner.empty() || owner != expectedOwner) {
            m_bus.disconnect();
            return false;
        }

        m_guard = std::make_unique<Inhibition>(
            [this](const std::string &destination,
                   bool enable) {
                return m_bus.request(destination, enable);
            });

        if (!m_guard->acquire(owner)) {
            disconnectAndReset(owner);
            return false;
        }

        if (m_bus.compositorOwner() != owner) {
            stop();
            return false;
        }

        return true;
    }

    bool stop()
    {
        if (!m_guard)
            return true;

        const std::string owner = m_guard->owner();

        const bool released = m_guard->release();

        disconnectAndReset(owner);

        return released;
    }

    bool active() const
    {
        return m_guard && m_guard->active();
    }

private:
    void disconnectAndReset(const std::string &owner)
    {
        m_bus.disconnect();

        if (m_guard) {
            m_guard->ownerDisconnected(owner);
            m_guard.reset();
        }
    }

    Transport m_bus;
    std::unique_ptr<Inhibition> m_guard;
};

using ShortcutRecordingGuard =
    BasicShortcutRecordingGuard<ShortcutInhibitionBus>;
