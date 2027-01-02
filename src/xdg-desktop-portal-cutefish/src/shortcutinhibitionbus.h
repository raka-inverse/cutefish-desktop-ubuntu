// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "shortcutinhibition.h"
#include "compositorowner.h"

#include <systemd/sd-bus.h>

#include <cstdint>
#include <memory>
#include <string>

class ShortcutInhibitionBus
{
public:
    using Result = ShortcutInhibition::Result;
    using Compositor = cutefish::portal::CompositorOwner;

    ShortcutInhibitionBus() = default;

    ~ShortcutInhibitionBus()
    {
        disconnect();
    }

    ShortcutInhibitionBus(const ShortcutInhibitionBus &) = delete;

    ShortcutInhibitionBus &operator=(
            const ShortcutInhibitionBus &) = delete;

    bool connect()
    {
        if (m_bus)
            return true;

        sd_bus *bus = nullptr;

        if (sd_bus_open_user(&bus) < 0)
            return false;

        if (sd_bus_set_method_call_timeout(
                    bus, 500000) < 0) {
            sd_bus_close_unref(bus);
            return false;
        }

        m_bus = bus;

        return true;
    }

    void disconnect()
    {
        if (m_bus)
            m_bus = sd_bus_close_unref(m_bus);
    }

    bool connected() const
    {
        return m_bus && sd_bus_is_open(m_bus) > 0;
    }

    std::string compositorOwner() const
    {
        if (!connected())
            return {};

        sd_bus_creds *raw = nullptr;

        if (sd_bus_get_name_creds(
                    m_bus,
                    Compositor::service,
                    SD_BUS_CREDS_UNIQUE_NAME,
                    &raw) < 0)
            return {};

        const std::unique_ptr<sd_bus_creds,
                decltype(&sd_bus_creds_unref)> creds(
                    raw, sd_bus_creds_unref);

        const char *name = nullptr;

        if (sd_bus_creds_get_unique_name(
                    creds.get(), &name) < 0 ||
            !name || name[0] != ':')
            return {};

        const std::string owner(name);

        if (!Compositor::authorize(m_bus, owner))
            return {};

        return owner;
    }

    Result request(const std::string &owner, bool enable)
    {
        if (!connected() ||
            owner.empty() ||
            owner.front() != ':')
            return Result::Rejected;

        if (enable &&
            !Compositor::authorize(m_bus, owner))
            return Result::Rejected;

        sd_bus_error error = SD_BUS_ERROR_NULL;
        sd_bus_message *reply = nullptr;

        const int result = sd_bus_call_method(
            m_bus,
            owner.c_str(),
            "/org/cutefish/Shortcuts1",
            "org.cutefish.Shortcuts1",
            "preventProcessingAccelerators",
            &error,
            &reply,
            "b",
            static_cast<int>(enable));

        const bool denied =
            sd_bus_error_has_name(
                &error, SD_BUS_ERROR_ACCESS_DENIED);

        sd_bus_error_free(&error);

        const std::unique_ptr<sd_bus_message,
                decltype(&sd_bus_message_unref)> response(
                    reply, sd_bus_message_unref);

        if (result < 0)
            return denied
                ? Result::Rejected
                : Result::Uncertain;

        if (!response)
            return Result::Uncertain;

        const char *sender =
                sd_bus_message_get_sender(response.get());

        if (!sender || owner != sender)
            return Result::Uncertain;

        if (sd_bus_message_has_signature(
                    response.get(), "") <= 0)
            return Result::Uncertain;

        return Result::Success;
    }

private:
    sd_bus *m_bus = nullptr;
};
