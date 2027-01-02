// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "base/dbus.h"
#include "servicesowner.h"
#include "shortcutapprovalbatch.h"

#include <chrono>
#include <climits>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>

class ShortcutPermissionClient
{
public:
    using Connection = cutefish::base::dbus::Connection;
    using Reply = cutefish::base::dbus::Reply;
    using Variant = cutefish::base::dbus::Variant;
    using VariantMap = cutefish::base::dbus::VariantMap;
    using PendingCall = cutefish::base::dbus::PendingCall;
    using ServicesOwner = cutefish::portal::ServicesOwner;

    enum class Decision {
        Allowed,
        Denied,
        Failed
    };

    using Callback = std::function<void(Decision)>;

    static constexpr const char *path =
            "/org/cutefish/Services/Permissions";

    static constexpr const char *interface =
            "org.cutefish.Services.Permissions";

    explicit ShortcutPermissionClient(Connection *bus)
        : m_bus(bus)
    {
    }

    ~ShortcutPermissionClient()
    {
        cancel();
    }

    ShortcutPermissionClient(
            const ShortcutPermissionClient &) = delete;

    ShortcutPermissionClient &operator=(
            const ShortcutPermissionClient &) = delete;

    static Decision decode(uint32_t response)
    {
        switch (response) {
        case 0:
            return Decision::Allowed;
        case 1:
            return Decision::Denied;
        default:
            return Decision::Failed;
        }
    }

    static bool validRequest(
            const std::string &token,
            const std::string &appId,
            const ShortcutApprovalBatch &batch)
    {
        return ShortcutPresentation::validText(token, 512) &&
               ShortcutPresentation::validText(appId, 255) &&
               batch.sealed() &&
               !batch.empty() &&
               !batch.summary().empty() &&
               batch.summary().size() <=
                   ShortcutPresentation::maxSummary;
    }

    bool prompt(const std::string &owner,
                const std::string &token,
                const std::string &appId,
                const std::string &parentWindow,
                const ShortcutApprovalBatch &batch,
                Callback callback)
    {
        if (!m_bus || !m_bus->bus() ||
            m_busy || !callback)
            return false;

        if (!validRequest(token, appId, batch))
            return false;

        if (parentWindow.size() > 1024)
            return false;

        if (!ServicesOwner::authorize(m_bus->bus(), owner))
            return false;

        VariantMap options{
            {"shortcut_summary", Variant(batch.summary())}
        };

        auto call = m_bus->newMethodCall(
                owner, path, interface, "Prompt");

        call.append(token,
                    std::string("global-shortcuts"),
                    appId,
                    parentWindow,
                    options);

        const auto generation = ++m_generation;
        const auto armed = std::make_shared<bool>(false);
        const std::weak_ptr<bool> alive = m_alive;

        m_busy = true;
        m_token = token;
        m_owner = owner;

        auto pending = m_bus->callAsync(
            call,
            [this, alive, armed, generation, owner,
             callback = std::move(callback)](
                    const Reply &reply) mutable {
                if (!*armed || alive.expired() ||
                    generation != m_generation)
                    return;

                *armed = false;

                auto done = std::move(callback);

                uint32_t response = 2;
                VariantMap results;

                Decision decision = Decision::Failed;

                if (!reply.isError() &&
                    reply.message().sender() == owner &&
                    reply.read(response, results) &&
                    ServicesOwner::authorize(
                        m_bus->bus(), owner))
                    decision = decode(response);

                if (alive.expired() ||
                    generation != m_generation)
                    return;

                if (decision == Decision::Failed)
                    dismiss();

                m_busy = false;
                m_owner.clear();
                m_token.clear();

                done(decision);
            },
            std::chrono::milliseconds(INT_MAX));

        if (pending.isNull()) {
            m_busy = false;
            m_token.clear();
            m_owner.clear();
            return false;
        }

        m_pending = std::move(pending);
        *armed = true;

        return true;
    }

    void cancel()
    {
        ++m_generation;

        m_pending.reset();

        if (m_busy)
            dismiss();

        m_busy = false;
        m_token.clear();
        m_owner.clear();
    }

    bool busy() const
    {
        return m_busy;
    }

private:
    void dismiss()
    {
        if (!m_bus || m_owner.empty() || m_token.empty())
            return;

        auto call = m_bus->newMethodCall(
                m_owner, path, interface, "Dismiss");

        call.append(m_token);
        m_bus->send(call);
    }

    Connection *m_bus;
    PendingCall m_pending;

    std::string m_owner;
    std::string m_token;

    uint64_t m_generation = 0;
    bool m_busy = false;

    std::shared_ptr<bool> m_alive =
            std::make_shared<bool>(true);
};
