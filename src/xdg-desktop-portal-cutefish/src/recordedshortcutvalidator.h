// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "base/dbus.h"
#include "shortcutpresentation.h"

#include <charconv>
#include <string_view>
#include <system_error>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

class RecordedShortcutValidator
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

    explicit RecordedShortcutValidator(Connection *bus)
        : m_bus(bus)
    {
    }

    ~RecordedShortcutValidator()
    {
        cancel();
    }

    RecordedShortcutValidator(const RecordedShortcutValidator &) = delete;
    RecordedShortcutValidator &operator=(const RecordedShortcutValidator &) = delete;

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

        const std::string prefix =
                "v1:" + std::to_string(value.keycode) +
                ":" + std::to_string(value.modifiers) + ":";

        std::string_view remaining(value.snapshot);

        if (!remaining.starts_with(prefix))
            return false;

        remaining.remove_prefix(prefix.size());

        const auto separator = remaining.find(':');

        if (separator == std::string_view::npos ||
            separator == 0)
            return false;

        const auto number = remaining.substr(0, separator);

        uint32_t keysym = 0;

        const auto parsed = std::from_chars(
                number.data(),
                number.data() + number.size(),
                keysym);

        if (parsed.ec != std::errc{} ||
            parsed.ptr != number.data() + number.size() ||
            keysym == 0 ||
            number != std::to_string(keysym))
            return false;

        remaining.remove_prefix(separator + 1);

        if (remaining.starts_with("command:"))
            remaining.remove_prefix(8);
        else if (remaining.starts_with("pc:"))
            remaining.remove_prefix(3);
        else
            return false;

        return remaining == value.label;
    }

    bool validate(const std::string &owner,
                  uint32_t keycode,
                  uint32_t modifiers,
                  Callback callback)
    {
        if (!m_bus || m_busy || !callback)
            return false;

        if (owner.empty() || owner.front() != ':')
            return false;

        if (!keycode || keycode > 767 ||
            (modifiers & ~uint32_t(15)) != 0)
            return false;

        auto call = m_bus->newMethodCall(
                owner, path, interface,
                "DescribePortalShortcut");

        call.append(keycode, modifiers);

        m_busy = true;
        const auto generation = ++m_generation;

        const std::weak_ptr<bool> alive = m_alive;

        // callAsync can report a send failure synchronously.
        // Only deliver callbacks for successfully queued calls.
        const auto armed = std::make_shared<bool>(false);

        auto pending = m_bus->callAsync(
            call,
            [this, alive, armed, generation, owner,
             keycode, modifiers,
             callback = std::move(callback)](
                    const Reply &reply) mutable {
                if (!*armed || alive.expired() ||
                    generation != m_generation)
                    return;

                *armed = false;
                m_busy = false;

                auto done = std::move(callback);

                Result result;
                result.keycode = keycode;
                result.modifiers = modifiers;

                if (reply.isError() ||
                    reply.message().sender() != owner ||
                    !reply.read(result.label,
                                result.snapshot) ||
                    !validResult(result)) {
                    done(std::nullopt);
                    return;
                }

                done(std::move(result));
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
