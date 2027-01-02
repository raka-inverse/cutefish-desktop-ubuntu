// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "shortcutrecorder.h"

#include "ui/event.h"
#include "ui/view.h"

#include <functional>
#include <utility>

class ShortcutRecorderView : public cutefish::ui::View
{
public:
    using Recorder = ShortcutRecorder;
    using Combination = Recorder::Combination;
    using Result = Recorder::Result;
    using KeyEvent = cutefish::ui::KeyEvent;

    std::function<void(Combination)> onCaptured;
    std::function<void()> onCancelled;
    std::function<void()> onInvalid;

    bool acceptsFocus() const override
    {
        return m_recorder.recording();
    }

    bool recording() const
    {
        return m_recorder.recording();
    }

    bool startRecording()
    {
        if (!m_recorder.start())
            return false;

        setFocus();

        return true;
    }

    void cancelRecording()
    {
        if (!m_recorder.cancel())
            return;

        auto callback = onCancelled;

        if (callback)
            callback();
    }

    void resetRecording()
    {
        m_recorder.reset();
    }

    std::optional<Combination> combination() const
    {
        return m_recorder.combination();
    }

protected:
    bool keyPress(const KeyEvent &event) override
    {
        if (!m_recorder.recording())
            return false;

        const auto result = m_recorder.press(
                event.keycode,
                event.modifiers,
                event.repeat);

        switch (result) {
        case Result::Captured: {
            const auto captured = m_recorder.combination();
            auto callback = onCaptured;

            if (captured && callback)
                callback(*captured);

            return true;
        }

        case Result::Cancelled: {
            auto callback = onCancelled;

            if (callback)
                callback();

            return true;
        }

        case Result::Invalid: {
            auto callback = onInvalid;

            if (callback)
                callback();

            return true;
        }

        case Result::Waiting:
        case Result::Ignored:
            return true;
        }

        return true;
    }

    bool keyRelease(const KeyEvent &) override
    {
        return m_recorder.recording();
    }

    void focusOut() override
    {
        if (!m_recorder.focusLost())
            return;

        auto callback = onCancelled;

        if (callback)
            callback();
    }

private:
    Recorder m_recorder;
};
