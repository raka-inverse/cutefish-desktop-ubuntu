// SPDX-License-Identifier: BSD-3-Clause

#pragma once
#include "shortcuteventstate.h"

#include "base/dbus.h"
#include "globalshortcutstate.h"
#include "shortcutapprovalbatch.h"
#include "requestobject.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <memory>
#include <string>
#include <utility>

class GlobalShortcutsSession
{
public:
    using Connection = cutefish::base::dbus::Connection;
    using MethodCall = cutefish::base::dbus::MethodCall;
    using Object = cutefish::base::dbus::Object;
    using NameWatch = cutefish::base::dbus::NameWatch;
    using Cleanup = std::function<void(GlobalShortcutsSession *)>;

    GlobalShortcutsSession(
            Connection *bus,
            std::string owner,
            std::string appId,
            std::string path,
            Cleanup cleanup)
        : m_bus(bus)
        , m_owner(std::move(owner))
        , m_state(m_owner, std::move(appId), std::move(path))
        , m_cleanup(std::move(cleanup))
    {
    }

    GlobalShortcutsSession(
            const GlobalShortcutsSession &) = delete;

    GlobalShortcutsSession &operator=(
            const GlobalShortcutsSession &) = delete;

    ShortcutEventState &events() { return m_events; }

    bool exportObject()
    {
        if (!m_bus || m_object || !m_cleanup ||
            m_owner.empty() || m_owner.front() != ':' ||
            m_state.appId().empty() ||
            !m_state.belongsTo(m_owner))
            return false;

        if (!m_state.path().starts_with(
                "/org/freedesktop/portal/desktop/session/"))
            return false;

        auto object = std::make_unique<Object>(
                m_bus,
                m_state.path(),
                "org.freedesktop.impl.portal.Session");

        object->addProperty("version", [] {
            return uint32_t(1);
        });

        object->addMethod("Close", "", "",
            [this](MethodCall &call) {
                if (call.message().sender() != m_owner) {
                    call.replyError(
                        "org.freedesktop.DBus.Error.AccessDenied",
                        "Only the session owner may close this session");
                    return;
                }

                call.reply();
                close();
            });

        if (!object->publish())
            return false;

        m_object = std::move(object);

        m_ownerWatch = watchRequester(
                m_bus, m_owner, [this] {
                    close();
                });

        return true;
    }

    bool close()
    {
        if (!m_state.close())
            return false;

        // The manager schedules destruction after this callback.
        m_edit.reset();
        m_candidate.reset();

        if (m_cleanup)
            m_cleanup(this);

        return true;
    }

    bool belongsTo(const std::string &sender) const
    {
        return m_state.belongsTo(sender);
    }

    const std::string &owner() const
    {
        return m_owner;
    }

    const std::string &path() const
    {
        return m_state.path();
    }

    const std::string &appId() const
    {
        return m_state.appId();
    }

    GlobalShortcutState &state()
    {
        return m_state;
    }

    const GlobalShortcutState &state() const
    {
        return m_state;
    }

    const ShortcutApprovalBatch &bindings() const
    {
        return m_bindings;
    }

    bool commitBindings(
            uint64_t generation,
            ShortcutApprovalBatch batch)
    {
        if (!batch.sealed() || batch.empty())
            return false;

        if (!m_state.registrationResult(generation, true))
            return false;

        m_bindings = std::move(batch);
        return true;
    }

    // Identity survives path reuse while an old callback holds its ticket.
    struct Edit {};
    using Ticket = std::shared_ptr<const Edit>;

    Ticket beginEdit()
    {
        if (!m_state.active() || m_edit || !m_bindings.sealed() || m_bindings.empty())
            return {};
        m_edit = std::make_shared<Edit>();
        return m_edit;
    }

    bool editing(const Ticket &ticket) const
    {
        return ticket && m_state.active() && m_edit == ticket;
    }

    bool cancelEdit(const Ticket &ticket)
    {
        if (!editing(ticket) || m_candidate)
            return false;
        m_edit.reset();
        return true;
    }

    bool stageEdit(const Ticket &ticket, ShortcutApprovalBatch batch)
    {
        if (!editing(ticket) || m_candidate || !batch.sealed() ||
            batch.size() != m_bindings.size())
            return false;
        bool changed = false;
        for (std::size_t i = 0; i < batch.size(); ++i) {
            const auto *a = m_bindings.item(i);
            const auto *b = batch.item(i);
            if (!a || !b || a->entry.id != b->entry.id ||
                a->entry.description != b->entry.description)
                return false;
            if (a->entry.keycode != b->entry.keycode ||
                a->entry.modifiers != b->entry.modifiers)
                changed = true;
        }
        // A query cannot distinguish a label-only change from the old state.
        if (!changed)
            return false;
        m_candidate.emplace(std::move(batch));
        return true;
    }

    bool replacing() const
    {
        return m_state.active() && m_candidate.has_value();
    }

    enum class Outcome { Keep, Commit, Unresolved };

    bool finishEdit(const Ticket &ticket, Outcome outcome)
    {
        if (!editing(ticket) || !m_candidate)
            return false;
        if (outcome == Outcome::Unresolved)
            return close();
        if (outcome == Outcome::Commit)
            m_bindings = std::move(*m_candidate);
        m_candidate.reset();
        m_edit.reset();
        return true;
    }

private:
    ShortcutEventState m_events;
    Ticket m_edit;
    std::optional<ShortcutApprovalBatch> m_candidate;
    Connection *m_bus;
    std::string m_owner;
    GlobalShortcutState m_state;
    Cleanup m_cleanup;
    ShortcutApprovalBatch m_bindings;

    std::unique_ptr<Object> m_object;
    NameWatch m_ownerWatch;
};
