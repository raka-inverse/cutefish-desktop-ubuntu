// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "shortcutinhibitionbus.h"

#include "base/timer.h"

#include <chrono>
#include <functional>
#include <iostream>
#include <memory>
#include <string>

class RecordingController
{
public:
    using Guard = ShortcutInhibition;
    using Bus = ShortcutInhibitionBus;

    explicit RecordingController(
            cutefish::base::EventLoop *loop)
        : m_timer(loop)
    {
        m_timer.setSingleShot(true);

        m_timer.onTimeout = [this] {
            if (!active())
                return;

            std::cout << "TIMEOUT: 15 seconds"
                      << std::endl;

            stop();

            auto callback = onTimeout;

            if (callback)
                callback();
        };
    }

    ~RecordingController()
    {
        m_timer.stop();
        stop();
    }

    RecordingController(const RecordingController &) = delete;

    RecordingController &operator=(
            const RecordingController &) = delete;

    bool start()
    {
        if (m_guard)
            return false;

        if (!m_bus.connect()) {
            std::cerr << "FAIL: D-Bus connection"
                      << std::endl;
            return false;
        }

        const auto owner = m_bus.compositorOwner();

        if (owner.empty()) {
            std::cerr << "FAIL: compositor authorization"
                      << std::endl;

            m_bus.disconnect();
            return false;
        }

        m_guard = std::make_unique<Guard>(
            [this](const std::string &destination,
                   bool enable) {
                return m_bus.request(destination, enable);
            });

        if (!m_guard->acquire(owner)) {
            std::cerr << "FAIL: inhibition acquisition"
                      << std::endl;

            m_guard.reset();
            m_bus.disconnect();
            return false;
        }

        m_timer.start(std::chrono::seconds(15));

        std::cout << "INHIBITION ACQUIRED: "
                  << owner << std::endl;

        return true;
    }

    void stop()
    {
        m_timer.stop();

        if (!m_guard)
            return;

        const bool released = m_guard->release();

        if (released) {
            std::cout << "INHIBITION RELEASED"
                      << std::endl;
        } else {
            std::cerr
                << "WARNING: release unconfirmed, disconnecting"
                << std::endl;

            m_bus.disconnect();
        }

        m_guard.reset();
        m_bus.disconnect();
    }

    bool active() const
    {
        return m_guard && m_guard->active();
    }

    std::function<void()> onTimeout;

private:
    Bus m_bus;
    std::unique_ptr<Guard> m_guard;
    cutefish::base::Timer m_timer;
};
