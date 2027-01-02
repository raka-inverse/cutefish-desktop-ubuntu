// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "base/dbus.h"
#include "shortcutpresentation.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

class ShortcutResolver
{
public:
    using Connection = cutefish::base::dbus::Connection;
    using Reply = cutefish::base::dbus::Reply;
    using PendingCall = cutefish::base::dbus::PendingCall;

    struct Result {
        uint32_t keycode = 0;
        uint32_t modifiers = 0;
        std::string label;
        std::string snapshot;
    };

    using Callback =
            std::function<void(std::optional<Result>)>;

    static constexpr const char *service =
            "org.cutefish.Shortcuts1";

    static constexpr const char *path =
            "/org/cutefish/Shortcuts1";

    static constexpr const char *interface =
            "org.cutefish.Shortcuts1";

    explicit ShortcutResolver(Connection *bus)
        : m_bus(bus)
    {
    }

    ~ShortcutResolver()
    {
        cancel();
    }

    ShortcutResolver(const ShortcutResolver &) = delete;
    ShortcutResolver &operator=(const ShortcutResolver &) = delete;

    static bool validResult(const Result &value)
    {
        if (value.keycode == 0 || value.keycode > 767)
            return false;

        if ((value.modifiers & ~uint32_t(15)) != 0)
            return false;

        if (!ShortcutPresentation::validText(
                value.label, ShortcutPresentation::maxLabel))
            return false;

        if (!ShortcutPresentation::validText(
                value.snapshot, 256))
            return false;

        return value.snapshot.starts_with("v1:");
    }

    using DetailedCallback =
        std::function<void(std::optional<Result>, bool)>;

    bool resolve(const std::string &owner,
                 const std::string &trigger,
                 Callback callback)
    {
        if (!callback)
            return false;

        return resolveDetailed(
            owner, trigger,
            [done = std::move(callback)](
                    std::optional<Result> result,
                    bool) {
                done(std::move(result));
            });
    }

    bool resolveDetailed(const std::string &owner,
                         const std::string &trigger,
                         DetailedCallback callback)
    {
        if (!m_bus || m_busy || !callback)
            return false;

        if (owner.empty() || owner.front() != ':')
            return false;

        if (!ShortcutPresentation::validText(trigger, 128))
            return false;

        auto call = m_bus->newMethodCall(
                owner, path, interface,
                "ResolvePortalShortcut");

        call.append(trigger);

        m_busy = true;
        const auto generation = ++m_generation;

        const std::weak_ptr<bool> alive = m_alive;

        // callAsync can report a send failure synchronously.
        // Only deliver callbacks for successfully queued calls.
        const auto armed = std::make_shared<bool>(false);

        auto pending = m_bus->callAsync(
            call,
            [this, alive, armed, generation, owner,
             callback = std::move(callback)](
                    const Reply &reply) mutable {
                if (!*armed || alive.expired() ||
                    generation != m_generation)
                    return;

                *armed = false;
                m_busy = false;

                auto done = std::move(callback);

                Result result;

                if (reply.isError() ||
                    reply.message().sender() != owner ||
                    !reply.read(result.keycode,
                                result.modifiers,
                                result.label,
                                result.snapshot)) {
                    done(std::nullopt, false);
                    return;
                }

                if (!validResult(result)) {
                    const bool unavailable =
                        result.keycode == 0 &&
                        result.modifiers == 0 &&
                        result.label.empty() &&
                        result.snapshot.empty();

                    done(std::nullopt, unavailable);
                    return;
                }

                done(std::move(result), false);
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
    Connection *m_bus;
    PendingCall m_pending;
    uint64_t m_generation = 0;
    bool m_busy = false;
    std::shared_ptr<bool> m_alive =
            std::make_shared<bool>(true);
};
