// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <cstdint>
#include <optional>

#include <linux/input-event-codes.h>

class ShortcutRecorder
{
public:
    enum class State {
        Idle,
        Recording,
        Captured,
        Cancelled
    };

    enum class Result {
        Ignored,
        Waiting,
        Captured,
        Cancelled,
        Invalid
    };

    struct Combination {
        uint32_t keycode = 0;
        uint32_t modifiers = 0;
    };

    bool start()
    {
        if (recording())
            return false;

        m_combination.reset();
        m_state = State::Recording;

        return true;
    }

    Result press(uint32_t keycode,
                 uint32_t modifiers,
                 bool repeat)
    {
        if (!recording() || repeat)
            return Result::Ignored;

        if (!keycode || keycode > KEY_MAX ||
            (modifiers & ~uint32_t(15)) != 0)
            return Result::Invalid;

        if (isModifier(keycode))
            return Result::Waiting;

        if (keycode == KEY_ESC && !modifiers) {
            cancel();
            return Result::Cancelled;
        }

        m_combination = Combination{
            keycode,
            modifiers
        };

        m_state = State::Captured;

        return Result::Captured;
    }

    bool cancel()
    {
        if (!recording())
            return false;

        m_combination.reset();
        m_state = State::Cancelled;

        return true;
    }

    bool focusLost()
    {
        return cancel();
    }

    void reset()
    {
        m_combination.reset();
        m_state = State::Idle;
    }

    bool recording() const
    {
        return m_state == State::Recording;
    }

    State state() const
    {
        return m_state;
    }

    std::optional<Combination> combination() const
    {
        return m_combination;
    }

private:
    static bool isModifier(uint32_t keycode)
    {
        switch (keycode) {
        case KEY_LEFTSHIFT:
        case KEY_RIGHTSHIFT:
        case KEY_LEFTCTRL:
        case KEY_RIGHTCTRL:
        case KEY_LEFTALT:
        case KEY_RIGHTALT:
        case KEY_LEFTMETA:
        case KEY_RIGHTMETA:
        case KEY_CAPSLOCK:
        case KEY_NUMLOCK:
        case KEY_SCROLLLOCK:
            return true;

        default:
            return false;
        }
    }

    State m_state = State::Idle;
    std::optional<Combination> m_combination;
};
