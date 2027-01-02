// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "servicesauthorization.h"

#include <memory>
#include <string>

namespace cutefish::portal {

class ServicesOwner
{
public:
    static constexpr const char *service =
            "org.cutefish.Services";

    static bool ownsName(sd_bus *bus,
                         const std::string &sender)
    {
        if (!bus || sender.empty() || sender.front() != ':')
            return false;

        sd_bus_creds *raw = nullptr;

        if (sd_bus_get_name_creds(
                    bus,
                    service,
                    SD_BUS_CREDS_UNIQUE_NAME,
                    &raw) < 0)
            return false;

        const std::unique_ptr<sd_bus_creds,
                decltype(&sd_bus_creds_unref)> creds(
                        raw, sd_bus_creds_unref);

        const char *owner = nullptr;

        if (sd_bus_creds_get_unique_name(
                    creds.get(), &owner) < 0 || !owner)
            return false;

        return sender == owner;
    }

    static bool authorize(sd_bus *bus,
                          const std::string &sender)
    {
        if (!ownsName(bus, sender))
            return false;

        if (!ServicesAuthorization::verifyIdentity(bus, sender))
            return false;

        return ownsName(bus, sender);
    }
};

} // namespace cutefish::portal
