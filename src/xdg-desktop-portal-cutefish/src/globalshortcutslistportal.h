// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "globalshortcutsregistrationportal.h"
#include "shortcutresults.h"

#include <cstdint>
#include <string>

class GlobalShortcutsListPortal
    : public GlobalShortcutsRegistrationPortal
{
public:
    explicit GlobalShortcutsListPortal(Connection *bus)
        : GlobalShortcutsRegistrationPortal(bus)
    {
    }

    ~GlobalShortcutsListPortal() override = default;

protected:
    void listShortcuts(MethodCall &call) final
    {
        if (!authorizeFrontend(call))
            return;

        ObjectPath handle;
        ObjectPath sessionHandle;

        if (!call.read(handle, sessionHandle)) {
            call.replyError(
                "org.freedesktop.DBus.Error.InvalidArgs",
                "Invalid ListShortcuts arguments");
            return;
        }

        if (!validRequestPath(handle.path) ||
            !Manager::validSessionPath(sessionHandle.path)) {
            call.reply(uint32_t(2), VariantMap{});
            return;
        }

        const auto sender = call.message().sender();

        auto *session = findSession(
                sessionHandle.path, sender);

        if (!session) {
            call.reply(uint32_t(2), VariantMap{});
            return;
        }

        using State = GlobalShortcutState::State;

        const auto state = session->state().state();

        if (state == State::Created) {
            if (registrationPending(sessionHandle.path) ||
                session->bindings().sealed() ||
                !session->bindings().empty()) {
                call.reply(uint32_t(2), VariantMap{});
                return;
            }

            call.reply(
                uint32_t(0),
                ShortcutResults::response(session->bindings()));

            return;
        }

        if (state != State::Active ||
            !session->bindings().sealed() ||
            session->bindings().empty()) {
            call.reply(uint32_t(2), VariantMap{});
            return;
        }

        const auto *owner = activeOwner(sessionHandle.path);

        if (!owner || owner->empty()) {
            call.reply(uint32_t(2), VariantMap{});
            return;
        }

        const std::string compositorOwner = *owner;

        if (!Compositor::authorize(
                    m_bus->bus(), compositorOwner) ||
            !Frontend::ownsName(m_bus->bus(), sender)) {
            call.reply(uint32_t(2), VariantMap{});
            return;
        }

        auto *current = findSession(
                sessionHandle.path, sender);

        const auto *currentOwner =
                activeOwner(sessionHandle.path);

        if (!current || current != session ||
            !current->state().active() ||
            !currentOwner ||
            *currentOwner != compositorOwner ||
            !current->bindings().sealed() ||
            current->bindings().empty()) {
            call.reply(uint32_t(2), VariantMap{});
            return;
        }

        call.reply(
            uint32_t(0),
            ShortcutResults::response(current->bindings()));
    }
};
