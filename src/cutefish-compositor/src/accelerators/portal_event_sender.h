// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <systemd/sd-bus.h>

#include <cstdint>
#include <memory>
#include <string>

#include "portal_owner.h"

namespace cutefish::accelerators {

class PortalEventSender
{
public:
    static constexpr const char *path =
            "/org/cutefish/Shortcuts1/Portal";

    static constexpr const char *interface =
            "org.cutefish.Shortcuts1.Portal";

    static bool send(sd_bus *bus,
                     const PortalOwner &owner,
                     const std::string &session,
                     const std::string &id,
                     bool pressed,
                     uint64_t timestamp)
    {
        if (!bus || !owner.verified())
            return false;

        const std::string destination = owner.owner();

        if (destination.empty() || destination.front() != ':')
            return false;

        if (session.empty() || id.empty() ||
            session.size() > 512 || id.size() > 256)
            return false;

        sd_bus_message *raw = nullptr;

        const char *member =
                pressed ? "Activated" : "Deactivated";

        if (sd_bus_message_new_signal(
                    bus, &raw, path, interface, member) < 0)
            return false;

        const std::unique_ptr<sd_bus_message,
                decltype(&sd_bus_message_unref)> message(
                    raw, sd_bus_message_unref);

        if (sd_bus_message_set_destination(
                    message.get(), destination.c_str()) < 0)
            return false;

        if (sd_bus_message_append(
                    message.get(), "sst",
                    session.c_str(), id.c_str(), timestamp) < 0)
            return false;

        if (!owner.accepts(destination))
            return false;

        return sd_bus_send(bus, message.get(), nullptr) >= 0;
    }
};

} // namespace cutefish::accelerators
