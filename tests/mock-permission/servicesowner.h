#pragma once

#include "base/dbus.h"

namespace cutefish::portal {

class ServicesOwner
{
public:
    static bool authorize(
            cutefish::base::dbus::Connection *bus,
            const std::string &owner)
    {
        return bus &&
               bus->authorized &&
               owner == ":1.18";
    }
};

} // namespace cutefish::portal
