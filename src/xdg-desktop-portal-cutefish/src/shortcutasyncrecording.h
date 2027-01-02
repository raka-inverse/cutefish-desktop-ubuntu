// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "shortcutrecordingguard.h"

#include "base/thread_pool.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>

template<typename Guard>
class BasicShortcutAsyncRecording
{
public:
    using Callback = std::function<void(bool)>;
    using Pool = cutefish::base::ThreadPool;
    using Job = cutefish::base::Job;

    enum class State {
        Idle,
        Acquiring,
        Active,
        Releasing
    };

    explicit BasicShortcutAsyncRecording(Pool &pool)
        : m_pool(pool)
    {
    }

    ~BasicShortcutAsyncRecording()
    {
        cancel();
    }

    BasicShortcutAsyncRecording(
        const BasicShortcutAsyncRecording &) = delete;

    BasicShortcutAsyncRecording &operator=(
        const BasicShortcutAsyncRecording &) = delete;

    bool start(std::string owner, Callback callback)
    {
        if (m_state != State::Idle ||
            owner.empty() ||
            owner.front() != ':' ||
            !callback ||
            !cutefish::base::EventLoop::current())
            return false;

        auto session = std::make_shared<Session>();

        m_session = session;
        m_state = State::Acquiring;

        const auto generation = ++m_generation;

        m_job = m_pool.run(
            [session, owner = std::move(owner)] {
                if (session->cancelled.load())
                    return false;

                const bool acquired =
                    session->guard.start(owner);

                if (session->cancelled.load()) {
                    session->guard.stop();
                    return false;
                }

                return acquired;
            },
            [this, generation,
             callback = std::move(callback)](
                    bool acquired) mutable {
                if (generation != m_generation)
                    return;

                m_state = acquired
                    ? State::Active
                    : State::Idle;

                if (!acquired)
                    m_session.reset();

                auto done = std::move(callback);
                done(acquired);
            });

        return true;
    }

    bool stop(Callback callback)
    {
        if (m_state != State::Active ||
            !m_session ||
            !callback ||
            !cutefish::base::EventLoop::current())
            return false;

        m_state = State::Releasing;

        const auto generation = ++m_generation;
        const auto session = m_session;

        m_job = m_pool.run(
            [session] {
                return session->guard.stop();
            },
            [this, generation,
             callback = std::move(callback)](
                    bool released) mutable {
                if (generation != m_generation)
                    return;

                m_session.reset();
                m_state = State::Idle;

                auto done = std::move(callback);
                done(released);
            });

        return true;
    }

    void cancel()
    {
        ++m_generation;

        m_job.cancel();

        auto session = std::move(m_session);

        m_state = State::Idle;

        if (!session)
            return;

        session->cancelled.store(true);

        m_pool.post([session] {
            session->guard.stop();
        });
    }

    State state() const
    {
        return m_state;
    }

    bool active() const
    {
        return m_state == State::Active;
    }

    bool busy() const
    {
        return m_state != State::Idle;
    }

private:
    struct Session {
        Guard guard;
        std::atomic<bool> cancelled{false};
    };

    // Must be a single-worker pool that outlives this object.
    Pool &m_pool;

    Job m_job;
    std::shared_ptr<Session> m_session;

    uint64_t m_generation = 0;
    State m_state = State::Idle;
};

using ShortcutAsyncRecording =
    BasicShortcutAsyncRecording<ShortcutRecordingGuard>;
