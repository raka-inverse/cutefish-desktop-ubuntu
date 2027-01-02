// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "globalshortcutsbindportal.h"
#include "shortcutresults.h"
#include "shortcuttransaction.h"

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

class GlobalShortcutsRegistrationPortal
    : public GlobalShortcutsBindPortal
{
public:
    using Transaction = ShortcutTransaction;
    using Outcome = Transaction::Outcome;
    using Client = ShortcutRegistrationClient;

    explicit GlobalShortcutsRegistrationPortal(Connection *bus)
        : GlobalShortcutsBindPortal(bus)
    {
    }

    ~GlobalShortcutsRegistrationPortal() override
    {
        shutdown();

        m_alive.reset();

        for (auto &[path, cleanup] : m_cleanup) {
            cleanup.client->cancel();
            cleanup.client->sendCleanup(cleanup.owner, path);
        }

        m_cleanup.clear();
        m_transactions.clear();
        m_activeOwners.clear();
    }

    std::size_t pendingTransactions() const
    {
        return m_transactions.size();
    }

    std::size_t activeRegistrations() const
    {
        return m_activeOwners.size();
    }

    std::size_t pendingCleanup() const
    {
        return m_cleanup.size();
    }

protected:
    bool registrationPending(
            const std::string &path) const override
    {
        return m_transactions.contains(path) ||
               m_cleanup.contains(path) ||
               m_activeOwners.contains(path);
    }

    void registerApproved(
            std::shared_ptr<Request> request,
            Batch batch) override
    {
        if (!request || request->done())
            return;

        auto *session = request->session();

        if (!session ||
            !batch.sealed() ||
            batch.empty() ||
            session->state().generation() !=
                request->generation() ||
            session->state().state() !=
                GlobalShortcutState::State::Registering) {
            request->finish(2);
            return;
        }

        const auto path = session->path();
        const auto owner = request->compositorOwner();

        if (registrationPending(path)) {
            request->finish(2);
            return;
        }

        auto transaction = std::make_shared<Transaction>(
            m_bus,
            [bus = m_bus](const std::string &candidate) {
                return bus && bus->bus() &&
                       Compositor::authorize(
                           bus->bus(), candidate);
            });

        const auto inserted = m_transactions.emplace(
            path, Pending{transaction, request});

        if (!inserted.second) {
            request->finish(2);
            return;
        }

        const std::weak_ptr<bool> alive = m_alive;
        const std::weak_ptr<Transaction> weak = transaction;

        const bool started = transaction->start(
            owner,
            path,
            std::move(batch),
            [this, alive, weak, path](Outcome outcome) {
                if (alive.expired())
                    return;

                const auto current = weak.lock();

                if (!current)
                    return;

                transactionFinished(path, current, outcome);
            });

        if (!started) {
            m_transactions.erase(path);
            request->finish(2);
        }
    }

    void bindingRequestFinished(Request *request) override
    {
        if (!request)
            return;

        std::shared_ptr<Transaction> transaction;

        for (const auto &[path, pending] : m_transactions) {
            const auto active = pending.request.lock();

            if (active && active.get() == request) {
                transaction = pending.transaction;
                break;
            }
        }

        if (transaction)
            transaction->cancel();
    }

    void releaseBindings(Session &session) override
    {
        const auto path = session.path();

        const auto pending = m_transactions.find(path);

        if (pending != m_transactions.end()) {
            auto transaction = pending->second.transaction;
            transaction->cancel();
        }

        const auto active = m_activeOwners.find(path);

        if (active == m_activeOwners.end())
            return;

        const auto owner = active->second;

        m_activeOwners.erase(active);

        beginCleanup(path, owner);
    }

    std::map<std::string, std::string> activeOwnerSnapshot() const { return m_activeOwners; }

    const std::string *activeOwner(
            const std::string &path) const
    {
        const auto it = m_activeOwners.find(path);

        return it == m_activeOwners.end()
                ? nullptr : &it->second;
    }

private:
    struct Pending {
        std::shared_ptr<Transaction> transaction;
        std::weak_ptr<Request> request;
    };

    struct Cleanup {
        std::string owner;
        std::shared_ptr<Client> client;
        NameWatch gone;
    };

    void transactionFinished(
            const std::string &path,
            const std::shared_ptr<Transaction> &transaction,
            Outcome outcome)
    {
        const auto it = m_transactions.find(path);

        if (it == m_transactions.end() ||
            it->second.transaction != transaction)
            return;

        auto request = it->second.request.lock();
        const auto owner = transaction->owner();

        m_transactions.erase(it);

        if (outcome == Outcome::CleanupUnconfirmed) {
            beginCleanup(path, owner);

            if (request && !request->done())
                request->finish(2);

            return;
        }

        if (outcome == Outcome::RolledBack) {
            if (request && !request->done())
                request->finish(2);

            return;
        }

        if (!request || request->done()) {
            beginCleanup(path, owner);
            return;
        }

        auto *session = request->session();

        if (!session ||
            session->path() != path ||
            session->state().generation() !=
                request->generation() ||
            session->state().state() !=
                GlobalShortcutState::State::Registering ||
            !Frontend::authorize(m_bus->bus(), session->owner()) ||
            !Compositor::authorize(m_bus->bus(), owner)) {
            beginCleanup(path, owner);
            request->finish(2);
            return;
        }

        const auto &batch = transaction->batch();

        const auto results = ShortcutResults::response(batch);

        if (!session->commitBindings(
                request->generation(), batch)) {
            beginCleanup(path, owner);
            request->finish(2);
            return;
        }

        m_activeOwners.emplace(path, owner);

        request->finish(0, results);
    }

    void beginCleanup(
            const std::string &path,
            const std::string &owner)
    {
        if (m_cleanup.contains(path))
            return;

        auto client = std::make_shared<Client>(m_bus);

        m_cleanup.emplace(path, Cleanup{owner, client, {}});

        const std::weak_ptr<bool> alive = m_alive;
        const std::weak_ptr<Client> weak = client;
        // Only the disappearance of the unique connection proves that
        // no bindings can remain on that compositor after a failed close.
        auto gone = watchRequester(m_bus, owner, [this, alive, weak, path] {
            if (alive.expired())
                return;
            later(m_alive, [this, weak, path] {
                const auto client = weak.lock();
                const auto it = m_cleanup.find(path);
                if (client && it != m_cleanup.end() && it->second.client == client) {
                    client->cancel();
                    m_cleanup.erase(it);
                }
            });
        });
        m_cleanup.at(path).gone = std::move(gone);

        const bool queued = client->closeSession(
            owner,
            path,
            [this, alive, weak, path](bool success) {
                if (alive.expired())
                    return;

                const auto current = weak.lock();

                if (!current)
                    return;

                const auto it = m_cleanup.find(path);

                if (it == m_cleanup.end() ||
                    it->second.client != current)
                    return;

                if (success) {
                    m_cleanup.erase(it);
                    return;
                }

                current->sendCleanup(it->second.owner, path);
            });

        if (!queued)
            client->sendCleanup(owner, path);
    }

    std::map<std::string, Pending> m_transactions;
    std::map<std::string, std::string> m_activeOwners;
    std::map<std::string, Cleanup> m_cleanup;

    std::shared_ptr<bool> m_alive =
            std::make_shared<bool>(true);
};
