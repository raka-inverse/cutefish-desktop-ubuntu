// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "base/dbus.h"
#include "shortcutapprovalbatch.h"
#include "shortcutresolver.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <tuple>
#include <vector>
#include <utility>

class ShortcutRegistrationClient
{
public:
    using Connection = cutefish::base::dbus::Connection;
    using Reply = cutefish::base::dbus::Reply;
    using PendingCall = cutefish::base::dbus::PendingCall;
    using Item = ShortcutApprovalBatch::Item;

    enum class Result {
        Registered,
        Rejected,
        Failed
    };

    using Callback = std::function<void(Result)>;
    using CleanupCallback = std::function<void(bool)>;

    explicit ShortcutRegistrationClient(Connection *bus)
        : m_bus(bus)
    {
    }

    ~ShortcutRegistrationClient()
    {
        cancel();
    }

    ShortcutRegistrationClient(
            const ShortcutRegistrationClient &) = delete;

    ShortcutRegistrationClient &operator=(
            const ShortcutRegistrationClient &) = delete;

    static bool validDestination(
            const std::string &owner,
            const std::string &session)
    {
        return !owner.empty() &&
               owner.front() == ':' &&
               owner.size() <= 255 &&
               ShortcutPresentation::validText(session, 512);
    }

    static bool validItem(const Item &item)
    {
        const auto &entry = item.entry;

        if (!ShortcutPresentation::validText(entry.id, 256))
            return false;

        if (entry.keycode == 0 || entry.keycode > 767)
            return false;

        if ((entry.modifiers & ~uint32_t(15)) != 0)
            return false;

        if (!ShortcutPresentation::validText(
                entry.keyLabel,
                ShortcutPresentation::maxLabel))
            return false;

        return ShortcutPresentation::validText(
                   item.snapshot, 256) &&
               item.snapshot.starts_with("v1:");
    }

    enum class Replacement { Committed, Rejected, Uncertain };

    enum class Observed { Before, After, Both, Diverged, Unknown };
    using ObservedRows = std::vector<std::tuple<std::string, uint32_t, uint32_t>>;

    static bool matchesBindings(const ShortcutApprovalBatch &batch,
                                const ObservedRows &rows)
    {
        if (!batch.sealed() || batch.empty() || batch.size() != rows.size())
            return false;
        for (std::size_t i = 0; i < batch.size(); ++i) {
            const auto *item = batch.item(i);
            if (!item || !validItem(*item))
                return false;
            const auto &e = item->entry;
            bool found = false;
            for (const auto &[id, code, mask] : rows)
                if (e.id == id && e.keycode == code && e.modifiers == mask)
                    found = true;
            if (!found)
                return false;
        }
        return true;
    }

    bool queryReplacement(const std::string &owner, const std::string &session,
                          const ShortcutApprovalBatch &before,
                          const ShortcutApprovalBatch &after,
                          std::function<void(Observed)> callback)
    {
        if (!m_bus || m_busy || !callback || !validDestination(owner, session) ||
            !before.sealed() || !after.sealed() || before.empty() ||
            before.size() != after.size())
            return false;
        auto call = m_bus->newMethodCall(owner, ShortcutResolver::path,
            ShortcutResolver::interface, "QueryPortalShortcuts");
        call.append(session);
        return queue(call, [owner, before, after, callback = std::move(callback)](const Reply &reply) {
            ObservedRows rows;
            if (reply.isError() || reply.message().sender() != owner ||
                reply.arguments().size() != 1 || !reply.read(rows) ||
                rows.size() > ShortcutPresentation::maxEntries) {
                callback(Observed::Unknown);
                return;
            }
            const bool old = matchesBindings(before, rows);
            const bool current = matchesBindings(after, rows);
            callback(old ? (current ? Observed::Both : Observed::Before)
                         : (current ? Observed::After : Observed::Diverged));
        });
    }

    bool replaceShortcuts(const std::string &owner, const std::string &session,
                          const ShortcutApprovalBatch &before,
                          const ShortcutApprovalBatch &after,
                          std::function<void(Replacement)> callback)
    {
        if (!m_bus || m_busy || !callback || !validDestination(owner, session) ||
            !before.sealed() || !after.sealed() || before.empty() ||
            before.size() != after.size() ||
            before.size() > ShortcutPresentation::maxEntries)
            return false;

        using Row = std::tuple<std::string, uint32_t, uint32_t,
                               uint32_t, uint32_t, std::string>;
        std::vector<Row> rows;
        for (std::size_t i = 0; i < before.size(); ++i) {
            const auto *a = before.item(i);
            const auto *b = after.item(i);
            if (!a || !b || !validItem(*a) || !validItem(*b) ||
                a->entry.id != b->entry.id ||
                a->entry.description != b->entry.description)
                return false;
            rows.emplace_back(a->entry.id, a->entry.keycode, a->entry.modifiers,
                              b->entry.keycode, b->entry.modifiers, b->snapshot);
        }

        auto call = m_bus->newMethodCall(owner, ShortcutResolver::path,
            ShortcutResolver::interface, "ReplacePortalShortcuts");
        call.append(session, rows);
        return queue(call, [owner, callback = std::move(callback)](const Reply &reply) {
            bool ok = false;
            // A missing reply does not establish whether commit took place.
            if (reply.isError() || reply.message().sender() != owner ||
                reply.arguments().size() != 1 || !reply.read(ok)) {
                callback(Replacement::Uncertain);
                return;
            }
            callback(ok ? Replacement::Committed : Replacement::Rejected);
        });
    }

    bool registerShortcut(
            const std::string &owner,
            const std::string &session,
            const Item &item,
            Callback callback)
    {
        if (!m_bus || m_busy || !callback ||
            !validDestination(owner, session) ||
            !validItem(item))
            return false;

        auto call = m_bus->newMethodCall(
                owner,
                ShortcutResolver::path,
                ShortcutResolver::interface,
                "RegisterPortalShortcut");

        call.append(session,
                    item.entry.id,
                    item.entry.keycode,
                    item.entry.modifiers,
                    item.snapshot);

        return queue(
            call,
            [owner, callback = std::move(callback)](
                    const Reply &reply) {
                bool registered = false;

                if (reply.isError() ||
                    reply.message().sender() != owner ||
                    reply.arguments().size() != 1 ||
                    !reply.read(registered)) {
                    callback(Result::Failed);
                    return;
                }

                callback(registered
                    ? Result::Registered
                    : Result::Rejected);
            });
    }

    bool closeSession(
            const std::string &owner,
            const std::string &session,
            CleanupCallback callback)
    {
        if (!m_bus || m_busy || !callback ||
            !validDestination(owner, session))
            return false;

        auto call = m_bus->newMethodCall(
                owner,
                ShortcutResolver::path,
                ShortcutResolver::interface,
                "ClosePortalSession");

        call.append(session);

        return queue(
            call,
            [owner, callback = std::move(callback)](
                    const Reply &reply) {
                callback(!reply.isError() &&
                         reply.message().sender() == owner &&
                         reply.arguments().empty());
            });
    }

    bool sendCleanup(
            const std::string &owner,
            const std::string &session)
    {
        if (!m_bus || !validDestination(owner, session))
            return false;

        auto call = m_bus->newMethodCall(
                owner,
                ShortcutResolver::path,
                ShortcutResolver::interface,
                "ClosePortalSession");

        call.append(session);

        return m_bus->send(call);
    }

    void cancel()
    {
        ++m_generation;
        m_busy = false;
        m_pending.reset();
    }

    bool busy() const
    {
        return m_busy;
    }

private:
    bool queue(
            const cutefish::base::dbus::Message &call,
            std::function<void(const Reply &)> callback)
    {
        m_busy = true;

        const auto generation = ++m_generation;
        const auto armed = std::make_shared<bool>(false);
        const std::weak_ptr<bool> alive = m_alive;

        auto pending = m_bus->callAsync(
            call,
            [this, alive, armed, generation,
             callback = std::move(callback)](
                    const Reply &reply) mutable {
                if (!*armed || alive.expired() ||
                    generation != m_generation)
                    return;

                *armed = false;
                m_busy = false;

                auto done = std::move(callback);
                done(reply);
            },
            std::chrono::seconds(3));

        if (pending.isNull()) {
            m_busy = false;
            return false;
        }

        m_pending = std::move(pending);
        *armed = true;

        return true;
    }

    Connection *m_bus;
    PendingCall m_pending;

    uint64_t m_generation = 0;
    bool m_busy = false;

    std::shared_ptr<bool> m_alive =
            std::make_shared<bool>(true);
};
