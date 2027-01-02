// SPDX-License-Identifier: BSD-3-Clause
#pragma once
#include "globalshortcutslistportal.h"
#include "shortcutchangedsignal.h"
#include "shortcuteditdraft.h"
#include "shortcutreplacementtransaction.h"
#include "shortcutpermissionclient.h"
#include <memory>
#include <string>
#include <utility>

class GlobalShortcutsConfigurePortal : public GlobalShortcutsListPortal
{
    using Base = GlobalShortcutsListPortal;
    using Permission = ShortcutPermissionClient;
    using Replace = ShortcutReplacementTransaction;
    enum class Phase { Dialog, PermissionPrompt, Sending, Done };
    struct Edit {
        explicit Edit(Connection *bus) : permission(bus), client(bus) {}
        std::string path, sender, compositor, services, parent, token;
        Session::Ticket ticket;
        std::shared_ptr<ShortcutConfigurationProvider> provider;
        Permission permission;
        ShortcutRegistrationClient client;
        Phase phase = Phase::Dialog;
    };
    using Operation = std::shared_ptr<Edit>;
    using Weak = std::weak_ptr<Edit>;
    Operation m_edit;
    uint64_t m_serial = 0;

    Session *current(const Operation &e) const
    {
        if (!e || e != m_edit || e->phase == Phase::Done)
            return nullptr;
        auto *s = findSession(e->path, e->sender);
        const auto *owner = activeOwner(e->path);
        return s && s->editing(e->ticket) && owner && *owner == e->compositor ? s : nullptr;
    }

    bool authorized(const Operation &e) const
    {
        return current(e) && Frontend::authorize(m_bus->bus(), e->sender) &&
               Compositor::authorize(m_bus->bus(), e->compositor) &&
               Services::authorize(m_bus->bus(), e->services) && current(e);
    }

    void retire(Operation e)
    {
        if (!e || e != m_edit)
            return;
        m_edit.reset();
        const auto phase = std::exchange(e->phase, Phase::Done);
        e->permission.cancel();
        e->client.cancel();
        if (phase == Phase::Dialog && e->provider)
            e->provider->cancel();
    }

    void abandon(const Operation &e)
    {
        if (auto *s = current(e))
            s->cancelEdit(e->ticket);
        retire(e);
    }

    void completed(const Operation &e, Session::Outcome result)
    {
        if (e != m_edit || e->phase != Phase::Sending)
            return;
        // finishEdit already consumed the ticket. A close retires the operation.
        auto *s = findSession(e->path, e->sender);
        if (s && result == Session::Outcome::Commit) {
            const auto *owner = activeOwner(e->path);
            if (!owner || *owner != e->compositor ||
                !Compositor::authorize(m_bus->bus(), e->compositor) ||
                !ShortcutChangedSignal::send(m_bus, e->sender, e->path, s->bindings())) {
                // Do not leave a live session with an unannounced replacement.
                s->close();
            }
        }
        retire(e);
    }

    void approved(const Operation &e, const Batch &batch, Permission::Decision decision)
    {
        if (e != m_edit || e->phase != Phase::PermissionPrompt)
            return;
        if (decision != Permission::Decision::Allowed || !authorized(e))
            return abandon(e);
        e->phase = Phase::Sending;
        const Weak weak = e;
        if (!Replace::start(e->client, e->compositor, e->ticket, batch,
                [this, weak]() -> Session * {
                    auto op = weak.lock();
                    return op && op->phase == Phase::Sending ? current(op) : nullptr;
                },
                [this, weak](Session::Outcome outcome) {
                    if (auto op = weak.lock())
                        completed(op, outcome);
                }))
            abandon(e);
    }

    void configured(const Operation &e, const std::optional<Batch> &batch)
    {
        if (e != m_edit || e->phase != Phase::Dialog)
            return;
        e->phase = Phase::PermissionPrompt;
        if (!batch || !authorized(e))
            return abandon(e);
        auto *s = current(e);
        if (!s || !ShortcutEditDraft::changed(s->bindings(), *batch))
            return abandon(e);
        const Weak weak = e;
        if (!e->permission.prompt(e->services, e->token, s->appId(), e->parent, *batch,
                [this, weak, copy = *batch](Permission::Decision decision) {
                    if (auto op = weak.lock())
                        approved(op, copy, decision);
                }))
            abandon(e);
    }

public:
    explicit GlobalShortcutsConfigurePortal(Connection *bus) : Base(bus) {}
    ~GlobalShortcutsConfigurePortal() override
    {
        shutdown();
        retire(m_edit);
    }

protected:
    void releaseBindings(Session &session) override
    {
        if (m_edit && m_edit->path == session.path())
            retire(m_edit);
        Base::releaseBindings(session);
    }

    void configureShortcuts(MethodCall &call) final
    {
        if (!authorizeFrontend(call))
            return;
        ObjectPath handle;
        std::string parent;
        VariantMap options;
        if (!call.read(handle, parent, options) || !Manager::validSessionPath(handle.path) ||
            parent.size() > 1024) {
            call.replyError("org.freedesktop.DBus.Error.InvalidArgs", "Invalid configuration");
            return;
        }
        const auto sender = call.message().sender();
        auto *s = findSession(handle.path, sender);
        const auto *owner = activeOwner(handle.path);
        if (!s || !owner || m_edit || !s->state().active()) {
            call.replyError("org.freedesktop.DBus.Error.Failed", "Session unavailable or busy");
            return;
        }
        auto e = std::make_shared<Edit>(m_bus);
        e->path = handle.path;
        e->sender = sender;
        e->parent = std::move(parent);
        e->compositor = *owner;
        e->token = "/org/freedesktop/portal/desktop/request/cutefish_edit/" +
                   std::to_string(++m_serial);
        auto draft = ShortcutEditDraft::restore(s->bindings());
        e->provider = createConfigurationProvider();
        if (!draft || !e->provider || !(e->ticket = s->beginEdit())) {
            call.replyError("org.freedesktop.DBus.Error.Failed", "Cannot start configuration");
            return;
        }
        m_edit = e;
        e->services = lookupOwner(m_bus, Services::service);
        if (!authorized(e)) {
            abandon(e);
            call.replyError("org.freedesktop.DBus.Error.Failed", "Configuration services unavailable");
            return;
        }
        const Weak weak = e;
        const auto app = s->appId();
        if (!e->provider->show(e->compositor, app, std::move(*draft),
                [this, weak](std::optional<Batch> value) {
                    if (auto op = weak.lock()) {
                        if (op->phase == Phase::Dialog)
                            configured(op, value);
                    }
                })) {
            abandon(e);
            call.replyError("org.freedesktop.DBus.Error.Failed", "Cannot open configuration");
            return;
        }
        call.reply();
    }
};
