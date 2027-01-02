// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "shortcutasyncrecording.h"

#include <functional>
#include <memory>
#include <string>
#include <utility>

class ShortcutRecordingInterface
{
public:
    using Callback = std::function<void(bool)>;

    virtual ~ShortcutRecordingInterface() = default;

    virtual bool start(
            const std::string &owner,
            Callback callback) = 0;

    virtual bool stop(Callback callback) = 0;

    virtual void cancel() = 0;
};

class ShortcutRecordingRuntime
{
public:
    ShortcutRecordingRuntime()
        : m_pool(1)
    {
    }

    ShortcutRecordingRuntime(
        const ShortcutRecordingRuntime &) = delete;

    ShortcutRecordingRuntime &operator=(
        const ShortcutRecordingRuntime &) = delete;

private:
    friend class NativeShortcutRecording;

    cutefish::base::ThreadPool m_pool;
};

class NativeShortcutRecording final
    : public ShortcutRecordingInterface
{
public:
    explicit NativeShortcutRecording(
            ShortcutRecordingRuntime &runtime)
        : m_recording(runtime.m_pool)
    {
    }

    ~NativeShortcutRecording() override
    {
        cancel();
    }

    bool start(
            const std::string &owner,
            Callback callback) override
    {
        return m_recording.start(
            owner, std::move(callback));
    }

    bool stop(Callback callback) override
    {
        return m_recording.stop(
            std::move(callback));
    }

    void cancel() override
    {
        m_recording.cancel();
    }

private:
    ShortcutAsyncRecording m_recording;
};
