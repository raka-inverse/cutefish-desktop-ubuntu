// SPDX-License-Identifier: BSD-3-Clause
#pragma once
#include "globalshortcutsinterface.h"
#include "globalshortcutssessionmanager.h"
#include "frontendowner.h"
#include "shortcutresults.h"
#include <systemd/sd-bus.h>

class ShortcutChangedSignal
{
public:
    using Connection = cutefish::base::dbus::Connection;
    using Frontend = cutefish::portal::FrontendOwner;
    using API = GlobalShortcutsInterface;

    // Called only after a confirmed replacement, using the original frontend.
    static bool send(Connection *bus, const std::string &frontend,
                     const std::string &session, const ShortcutApprovalBatch &batch)
    {
        if (!bus || !bus->bus() || frontend.empty() || frontend.front() != ':' ||
            frontend.find('\0') != std::string::npos ||
            !GlobalShortcutsSessionManager::validSessionPath(session) ||
            !batch.sealed() || batch.empty())
            return false;
        const auto rows = ShortcutResults::shortcuts(batch);
        if (rows.size() != batch.size())
            return false;
        auto signal = bus->newSignal(API::path, API::interface, "ShortcutsChanged");
        if (signal.isNull() ||
            sd_bus_message_set_destination(signal.get(), frontend.c_str()) < 0)
            return false;
        signal.append(cutefish::base::dbus::ObjectPath{session}, rows);
        if (signal.isNull() || sd_bus_message_has_signature(signal.get(), "oa(sa{sv})") <= 0)
            return false;
        return Frontend::authorize(bus->bus(), frontend) && bus->send(signal);
    }
};
