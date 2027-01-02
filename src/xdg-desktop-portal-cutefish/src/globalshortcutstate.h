// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <cstdint>
#include <string>
#include <utility>

class GlobalShortcutState
{
public:
    enum class State {
        Created,
        AwaitingPermission,
        Registering,
        Active,
        Closed
    };

    GlobalShortcutState(std::string owner,
                        std::string appId,
                        std::string path)
        : m_owner(std::move(owner))
        , m_appId(std::move(appId))
        , m_path(std::move(path))
    {
    }

    bool belongsTo(const std::string &sender) const
    {
        return m_state != State::Closed &&
               !m_owner.empty() &&
               sender == m_owner;
    }

    bool beginPermission()
    {
        if (m_state != State::Created)
            return false;

        ++m_generation;
        m_state = State::AwaitingPermission;
        return true;
    }

    bool permissionResult(uint64_t generation, bool approved)
    {
        if (m_state != State::AwaitingPermission ||
            generation != m_generation)
            return false;

        m_state = approved
                ? State::Registering
                : State::Created;

        return true;
    }

    bool registrationResult(uint64_t generation, bool success)
    {
        if (m_state != State::Registering ||
            generation != m_generation)
            return false;

        m_state = success
                ? State::Active
                : State::Created;

        return true;
    }

    bool cancelPending()
    {
        if (m_state != State::AwaitingPermission &&
            m_state != State::Registering)
            return false;

        ++m_generation;
        m_state = State::Created;
        return true;
    }

    bool close()
    {
        if (m_state == State::Closed)
            return false;

        ++m_generation;
        m_state = State::Closed;
        return true;
    }

    bool active() const
    {
        return m_state == State::Active;
    }

    State state() const
    {
        return m_state;
    }

    uint64_t generation() const
    {
        return m_generation;
    }

    const std::string &appId() const
    {
        return m_appId;
    }

    const std::string &path() const
    {
        return m_path;
    }

private:
    std::string m_owner;
    std::string m_appId;
    std::string m_path;

    State m_state = State::Created;
    uint64_t m_generation = 0;
};
