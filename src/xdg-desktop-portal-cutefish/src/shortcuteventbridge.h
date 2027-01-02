// SPDX-License-Identifier: BSD-3-Clause
#pragma once
#include "globalshortcutsinterface.h"
#include "globalshortcutssession.h"
#include "shortcuteventstate.h"
#include "compositorowner.h"
#include "frontendowner.h"
#include <systemd/sd-bus.h>
#include <functional>
#include <string_view>

class ShortcutEventBridge {
    using API = GlobalShortcutsInterface;
    using Message = cutefish::base::dbus::Message;
    using Match = cutefish::base::dbus::Match;
    using Connection = API::Connection;
    using Session = GlobalShortcutsSession;
    using Front = cutefish::portal::FrontendOwner;
    using Comp = cutefish::portal::CompositorOwner;
    static constexpr auto path = "/org/cutefish/Shortcuts1/Portal";
    static constexpr auto iface = "org.cutefish.Shortcuts1.Portal";
public:
    using Lookup = std::function<Session *(const std::string &, const std::string &)>;
    explicit ShortcutEventBridge(Connection *bus) : m_bus(bus) {}
    ShortcutEventBridge(const ShortcutEventBridge &) = delete;
    ShortcutEventBridge &operator=(const ShortcutEventBridge &) = delete;

    bool start(Lookup lookup) {
        if (!m_bus || !m_bus->bus() || !lookup || m_lookup)
            return false;
        cutefish::base::dbus::MatchRule rule;
        rule.path = path;
        rule.interface = iface;
        rule.member = "Activated";
        auto down = m_bus->subscribe(rule,[this](const Message &m){ receive(m,true); });
        rule.member = "Deactivated";
        auto up = m_bus->subscribe(rule,[this](const Message &m){ receive(m,false); });
        if (down.isNull() || up.isNull())
            return false;
        m_lookup = std::move(lookup);
        m_down = std::move(down);
        m_up = std::move(up);
        return true;
    }
private:
    void receive(const Message &m, bool down) {
        if (!m_lookup || m.isNull() || m.signature() != "sst")
            return;
        const char *dest = sd_bus_message_get_destination(m.get());
        const char *self = nullptr;
        if (!dest || sd_bus_get_unique_name(m_bus->bus(), &self)<0 ||
            !self || std::string_view(dest) != self)
            return;
        std::string session,id;
        uint64_t time = 0;
        if (!m.read(session,id,time) || session.size()>512 || id.size()>256)
            return;
        const auto sender = m.sender();
        auto *s = m_lookup(session,sender);
        if (!s || s->path()!=session || !s->state().active())
            return;
        const auto &batch = s->bindings();
        bool found = false;
        for (std::size_t i=0; i<batch.size(); ++i) {
            auto *item = batch.item(i);
            if (item && item->entry.id==id)
                found = true;
        }
        if (!found || !s->events().accepts(id,down,time))
            return;
        const auto target = s->owner();
        if (!Comp::authorize(m_bus->bus(),sender) ||
            !Front::authorize(m_bus->bus(),target) || m_lookup(session,sender)!=s)
            return;
        auto out = m_bus->newSignal(API::path,API::interface,down?"Activated":"Deactivated");
        if (out.isNull() || sd_bus_message_set_destination(out.get(),target.c_str())<0)
            return;
        out.append(cutefish::base::dbus::ObjectPath{session},id,time,cutefish::base::dbus::VariantMap{});
        if (out.isNull() || sd_bus_message_has_signature(out.get(),"osta{sv}")<=0 ||
            !m_bus->send(out) || !s->events().delivered(id,down,time))
            s->close();
    }
    Connection *m_bus;
    Lookup m_lookup;
    Match m_down, m_up;
};
