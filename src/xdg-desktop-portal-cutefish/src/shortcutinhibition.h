// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <functional>
#include <string>
#include <utility>

class ShortcutInhibition
{
public:
    enum class State {
        Idle,
        Active,
        CleanupPending
    };

    enum class Result {
        Success,
        Rejected,
        Uncertain
    };

    using Transport = std::function<Result(
            const std::string &, bool)>;

    explicit ShortcutInhibition(Transport transport)
        : m_transport(std::move(transport))
    {
    }

    ~ShortcutInhibition()
    {
        release();
    }

    ShortcutInhibition(const ShortcutInhibition &) = delete;

    ShortcutInhibition &operator=(
            const ShortcutInhibition &) = delete;

    bool acquire(const std::string &owner)
    {
        if (!m_transport ||
            m_state != State::Idle ||
            owner.empty() ||
            owner.front() != ':')
            return false;

        m_owner = owner;

        const auto result = m_transport(m_owner, true);

        if (result == Result::Success) {
            m_state = State::Active;
            return true;
        }

        if (result == Result::Uncertain) {
            m_state = State::CleanupPending;
            release();
            return false;
        }

        clear();
        return false;
    }

    bool release()
    {
        if (m_state == State::Idle)
            return true;

        if (!m_transport || m_owner.empty())
            return false;

        m_state = State::CleanupPending;

        if (m_transport(m_owner, false) != Result::Success)
            return false;

        clear();
        return true;
    }

    void ownerDisconnected(const std::string &owner)
    {
        if (!owner.empty() && owner == m_owner)
            clear();
    }

    bool active() const
    {
        return m_state == State::Active;
    }

    bool cleanupPending() const
    {
        return m_state == State::CleanupPending;
    }

    State state() const
    {
        return m_state;
    }

    const std::string &owner() const
    {
        return m_owner;
    }

private:
    void clear()
    {
        m_owner.clear();
        m_state = State::Idle;
    }

    Transport m_transport;
    State m_state = State::Idle;
    std::string m_owner;
};
