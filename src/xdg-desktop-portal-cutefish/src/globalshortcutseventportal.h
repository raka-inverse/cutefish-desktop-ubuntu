// SPDX-License-Identifier: BSD-3-Clause
#pragma once
#include <chrono>
#include "globalshortcutsconfigureportal.h"
#include "shortcuteventbridge.h"

class GlobalShortcutsEventPortal : public GlobalShortcutsConfigurePortal
{
public:
    explicit GlobalShortcutsEventPortal(Connection *bus)
        : GlobalShortcutsConfigurePortal(bus), m_bridge(bus) {}

    bool startEvents()
    {
        if (!m_bus || !m_bus->bus() || !m_ownerChanges.isNull())
            return false;
        cutefish::base::dbus::MatchRule rule;
        rule.sender = "org.freedesktop.DBus";
        rule.path = "/org/freedesktop/DBus";
        rule.interface = "org.freedesktop.DBus";
        rule.member = "NameOwnerChanged";
        rule.arg0 = Compositor::service;
        m_ownerChanges = m_bus->subscribe(rule, [this](const cutefish::base::dbus::Message &m) {
            std::string name, previous, next;
            if (m.sender() != "org.freedesktop.DBus" || m.signature() != "sss" ||
                !m.read(name, previous, next) || name != Compositor::service ||
                previous.empty() || previous == next)
                return;
            for (const auto &[path, owner] : activeOwnerSnapshot()) {
                if (owner != previous)
                    continue;
                auto *s = frontendSession(path);
                const auto *live = activeOwner(path);
                if (!s || !live || *live != previous)
                    continue;
                releaseHeld(*s);
                s->close();
            }
        });
        if (m_ownerChanges.isNull())
            return false;
        return m_bridge.start([this](const std::string &path,
                                     const std::string &sender) -> Session * {
            const auto *owner = activeOwner(path);
            if (!owner || *owner != sender)
                return nullptr;
            return frontendSession(path);
        });
    }
private:
    void releaseHeld(Session &session)
    {
        const auto target = session.owner();
        if (!Frontend::authorize(m_bus->bus(), target))
            return;
        const auto &batch = session.bindings();
        for (std::size_t i = 0; i < batch.size(); ++i) {
            const auto *item = batch.item(i);
            if (!item || !session.events().active(item->entry.id))
                continue;
            const auto now = std::chrono::steady_clock::now().time_since_epoch();
            const uint64_t time = std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
            auto signal = m_bus->newSignal(GlobalShortcutsInterface::path,
                GlobalShortcutsInterface::interface, "Deactivated");
            if (signal.isNull() || sd_bus_message_set_destination(signal.get(), target.c_str()) < 0)
                continue;
            signal.append(ObjectPath{session.path()}, item->entry.id, time, VariantMap{});
            if (!signal.isNull() && sd_bus_message_has_signature(signal.get(),"osta{sv}") > 0)
                m_bus->send(signal);
        }
    }
    cutefish::base::dbus::Match m_ownerChanges;
    ShortcutEventBridge m_bridge;
};
