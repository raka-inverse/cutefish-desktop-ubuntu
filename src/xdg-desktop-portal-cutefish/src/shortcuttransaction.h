// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "shortcutregistrationclient.h"
#include "shortcutregistrationstate.h"

#include <functional>
#include <memory>
#include <string>
#include <utility>

class ShortcutTransaction
    : public std::enable_shared_from_this<ShortcutTransaction>
{
public:
    using Client = ShortcutRegistrationClient;
    using State = ShortcutRegistrationState;
    using Phase = State::Phase;
    using Batch = ShortcutApprovalBatch;
    using Connection = Client::Connection;

    enum class Outcome {
        Committed,
        RolledBack,
        CleanupUnconfirmed
    };

    using Callback = std::function<void(Outcome)>;
    using OwnerCheck = std::function<bool(const std::string &)>;

    ShortcutTransaction(Connection *bus, OwnerCheck check)
        : m_client(bus)
        , m_check(std::move(check))
    {
    }

    ~ShortcutTransaction()
    {
        m_client.cancel();

        if (m_started && !m_finished)
            m_client.sendCleanup(m_owner, m_session);
    }

    ShortcutTransaction(const ShortcutTransaction &) = delete;

    ShortcutTransaction &operator=(
            const ShortcutTransaction &) = delete;

    bool start(std::string owner,
               std::string session,
               Batch batch,
               Callback callback)
    {
        if (m_started || !callback || !m_check)
            return false;

        const auto self = weak_from_this().lock();

        if (!self)
            return false;

        if (!Client::validDestination(owner, session) ||
            !m_check(owner))
            return false;

        if (!m_state.begin(std::move(batch)))
            return false;

        m_owner = std::move(owner);
        m_session = std::move(session);
        m_callback = std::move(callback);
        m_started = true;

        registerNext();

        return true;
    }

    void cancel()
    {
        if (!m_started || m_finished || m_rollingBack)
            return;

        rollback();
    }

    bool finished() const
    {
        return m_finished;
    }

    bool rollingBack() const
    {
        return m_rollingBack;
    }

    const Batch &batch() const
    {
        return m_state.batch();
    }

    const std::string &owner() const
    {
        return m_owner;
    }

    const std::string &session() const
    {
        return m_session;
    }

private:
    void registerNext()
    {
        if (m_finished || m_rollingBack)
            return;

        if (!m_check(m_owner)) {
            rollback();
            return;
        }

        if (m_state.phase() == Phase::Committed) {
            complete(Outcome::Committed);
            return;
        }

        const auto *item = m_state.next();

        if (!item) {
            rollback();
            return;
        }

        const auto generation = m_state.generation();
        const auto weak = weak_from_this();

        const bool queued = m_client.registerShortcut(
            m_owner,
            m_session,
            *item,
            [weak, generation](Client::Result result) {
                const auto self = weak.lock();

                if (!self || self->m_finished ||
                    self->m_rollingBack)
                    return;

                const bool success =
                    result == Client::Result::Registered;

                if (!self->m_state.acknowledge(
                        generation, success))
                    return;

                if (!success) {
                    self->rollback();
                    return;
                }

                self->registerNext();
            });

        if (!queued)
            rollback();
    }

    void rollback()
    {
        if (m_finished || m_rollingBack)
            return;

        m_rollingBack = true;
        m_client.cancel();

        if (m_state.phase() != Phase::RollingBack)
            m_state.beginRollback();

        const auto generation = m_state.generation();
        const auto weak = weak_from_this();

        const bool queued = m_client.closeSession(
            m_owner,
            m_session,
            [weak, generation](bool success) {
                const auto self = weak.lock();

                if (!self || self->m_finished)
                    return;

                if (success &&
                    self->m_state.rollbackFinished(generation)) {
                    self->complete(Outcome::RolledBack);
                    return;
                }

                self->m_client.sendCleanup(
                    self->m_owner, self->m_session);

                self->complete(Outcome::CleanupUnconfirmed);
            });

        if (!queued) {
            m_client.sendCleanup(m_owner, m_session);
            complete(Outcome::CleanupUnconfirmed);
        }
    }

    void complete(Outcome outcome)
    {
        if (m_finished)
            return;

        m_finished = true;

        auto callback = std::move(m_callback);

        if (callback)
            callback(outcome);
    }

    Client m_client;
    State m_state;
    OwnerCheck m_check;
    Callback m_callback;

    std::string m_owner;
    std::string m_session;

    bool m_started = false;
    bool m_finished = false;
    bool m_rollingBack = false;
};
