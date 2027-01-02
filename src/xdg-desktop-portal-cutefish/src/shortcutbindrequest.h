// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "compositorowner.h"
#include "frontendowner.h"
#include "globalshortcutssession.h"
#include "requestobject.h"
#include "servicesowner.h"
#include "shortcutpreferredresolver.h"
#include "shortcutconfigurationprovider.h"
#include "shortcutbatchintegrity.h"
#include "shortcutpermissionclient.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

class ShortcutBindRequest
    : public std::enable_shared_from_this<ShortcutBindRequest>
{
public:
    using Connection = cutefish::base::dbus::Connection;
    using MethodCall = cutefish::base::dbus::MethodCall;
    using Object = cutefish::base::dbus::Object;
    using VariantMap = cutefish::base::dbus::VariantMap;

    using Session = GlobalShortcutsSession;
    using Entries = ShortcutRequestParser::Entries;
    using Batch = ShortcutApprovalBatch;
    using Resolver = ShortcutPreferredResolver;
    using Draft = ShortcutConfigurationDraft;
    using Configuration = ShortcutConfigurationProvider;
    using Permission = ShortcutPermissionClient;

    using Compositor = cutefish::portal::CompositorOwner;
    using Frontend = cutefish::portal::FrontendOwner;
    using Services = cutefish::portal::ServicesOwner;

    using Approved = std::function<void(
            std::shared_ptr<ShortcutBindRequest>,
            Batch)>;

    using Finished = std::function<void(
            ShortcutBindRequest *)>;

    ShortcutBindRequest(
            Connection *bus,
            MethodCall call,
            Session *session,
            std::string path,
            std::string parentWindow,
            Approved approved,
            Finished finished)
        : m_bus(bus)
        , m_call(std::move(call))
        , m_session(session)
        , m_path(std::move(path))
        , m_parentWindow(std::move(parentWindow))
        , m_approved(std::move(approved))
        , m_finished(std::move(finished))
        , m_resolver(bus, [bus](const std::string &owner) {
            return bus && bus->bus() &&
                   Compositor::authorize(bus->bus(), owner);
        })
        , m_permission(bus)
    {
    }

    ShortcutBindRequest(
            const ShortcutBindRequest &) = delete;

    ShortcutBindRequest &operator=(
            const ShortcutBindRequest &) = delete;

    bool setConfigurationProvider(
            std::shared_ptr<Configuration> provider)
    {
        if (m_started || m_done || !provider ||
            m_configuration)
            return false;

        m_configuration = std::move(provider);
        return true;
    }

    bool start(Entries entries,
               const std::string &compositorOwner,
               const std::string &servicesOwner)
    {
        if (m_started || m_done ||
            !m_session || !m_bus || !m_bus->bus() ||
            !m_approved || !m_finished)
            return false;

        const auto self = weak_from_this().lock();

        if (!self)
            return false;

        const auto sender = m_call.message().sender();

        if (!m_session->belongsTo(sender) ||
            !Frontend::authorize(m_bus->bus(), sender) ||
            !Compositor::authorize(m_bus->bus(), compositorOwner) ||
            !Services::authorize(m_bus->bus(), servicesOwner))
            return false;

        const auto weak = weak_from_this();

        m_object = exportRequest(
            m_bus, m_path,
            [weak](MethodCall &call) {
                const auto request = weak.lock();

                if (!request)
                    return;

                if (call.message().sender() !=
                    request->m_call.message().sender()) {
                    call.replyError(
                        "org.freedesktop.DBus.Error.AccessDenied",
                        "Only the request owner may cancel");
                    return;
                }

                call.reply();
                request->cancel();
            });

        if (!m_object)
            return false;

        if (!m_session->state().beginPermission()) {
            m_object.reset();
            return false;
        }

        m_started = true;
        m_generation = m_session->state().generation();
        m_compositorOwner = compositorOwner;
        m_servicesOwner = servicesOwner;

        m_requested = entries;

        const bool queued = m_resolver.start(
            compositorOwner,
            std::move(entries),
            [weak](std::optional<Draft> draft) {
                if (auto request = weak.lock())
                    request->resolved(std::move(draft));
            });

        if (!queued)
            finish(2);

        return true;
    }

    void cancel()
    {
        finish(1);
    }

    void finish(uint32_t response,
                const VariantMap &results = {})
    {
        if (m_done)
            return;

        // Successful completion requires committed bindings.
        if (response == 0 &&
            (!m_session || !m_session->state().active()))
            response = 2;

        const auto keepAlive = weak_from_this().lock();

        m_done = true;

        m_resolver.cancel();

        if (m_configuring && m_configuration) {
            m_configuring = false;
            m_configuration->cancel();
        }

        m_permission.cancel();
        m_object.reset();

        if (response != 0 && m_session && m_started &&
            m_session->state().generation() == m_generation)
            m_session->state().cancelPending();

        if (!m_call.isReplied()) {
            if (response == 0)
                m_call.reply(response, results);
            else
                m_call.reply(response, VariantMap{});
        }

        m_session = nullptr;

        auto finished = std::move(m_finished);

        if (finished)
            finished(this);
    }

    bool done() const
    {
        return m_done;
    }

    uint64_t generation() const
    {
        return m_generation;
    }

    const std::string &path() const
    {
        return m_path;
    }

    const std::string &compositorOwner() const
    {
        return m_compositorOwner;
    }

    Session *session() const
    {
        return m_done ? nullptr : m_session;
    }

private:
    bool current() const
    {
        return !m_done && m_started && m_session &&
               m_session->belongsTo(m_call.message().sender()) &&
               m_session->state().generation() == m_generation;
    }

    void resolved(std::optional<Draft> draft)
    {
        if (!current() || !draft || !draft->active()) {
            finish(2);
            return;
        }

        if (!Frontend::authorize(
                    m_bus->bus(), m_call.message().sender()) ||
            !Compositor::authorize(
                    m_bus->bus(), m_compositorOwner)) {
            finish(2);
            return;
        }

        if (draft->complete()) {
            configured(draft->build(), false);
            return;
        }

        if (!m_configuration) {
            finish(2);
            return;
        }

        const auto weak = weak_from_this();

        const auto configuration = m_configuration;

        m_configuring = true;

        const bool shown = configuration->show(
            m_compositorOwner,
            m_session->appId(),
            std::move(*draft),
            [weak](std::optional<Batch> batch) {
                if (auto request = weak.lock()) {
                    if (!request->m_configuring ||
                        request->m_done)
                        return;

                    request->m_configuring = false;
                    request->configured(
                        std::move(batch), true);
                }
            });

        if (!shown && m_configuring) {
            m_configuring = false;
            finish(2);
        }
    }

    void configured(std::optional<Batch> batch,
                    bool fromDialog)
    {
        if (!current()) {
            finish(2);
            return;
        }

        if (!batch) {
            finish(fromDialog ? 1 : 2);
            return;
        }

        if (!ShortcutBatchIntegrity::matches(m_requested, *batch)) {
            finish(2);
            return;
        }

        if (!Frontend::authorize(
                    m_bus->bus(), m_call.message().sender()) ||
            !Compositor::authorize(
                    m_bus->bus(), m_compositorOwner) ||
            !Services::authorize(
                    m_bus->bus(), m_servicesOwner)) {
            finish(2);
            return;
        }

        m_batch = std::move(*batch);

        const auto weak = weak_from_this();

        const bool queued = m_permission.prompt(
            m_servicesOwner,
            m_path,
            m_session->appId(),
            m_parentWindow,
            m_batch,
            [weak](Permission::Decision decision) {
                if (auto request = weak.lock())
                    request->answered(decision);
            });

        if (!queued)
            finish(2);
    }

    void answered(Permission::Decision decision)
    {
        if (!current()) {
            finish(2);
            return;
        }

        if (decision != Permission::Decision::Allowed) {
            finish(decision == Permission::Decision::Denied
                   ? 1u : 2u);
            return;
        }

        if (!Frontend::authorize(
                    m_bus->bus(), m_call.message().sender()) ||
            !Compositor::authorize(
                    m_bus->bus(), m_compositorOwner) ||
            !Services::authorize(
                    m_bus->bus(), m_servicesOwner)) {
            finish(2);
            return;
        }

        if (!m_session->state().permissionResult(
                    m_generation, true)) {
            finish(2);
            return;
        }

        auto approved = std::move(m_approved);

        if (!approved) {
            finish(2);
            return;
        }

        approved(shared_from_this(), std::move(m_batch));
    }

    Connection *m_bus;
    MethodCall m_call;
    Session *m_session;

    std::string m_path;
    std::string m_parentWindow;
    std::string m_compositorOwner;
    std::string m_servicesOwner;

    Approved m_approved;
    Finished m_finished;

    std::shared_ptr<Configuration> m_configuration;
    bool m_configuring = false;

    Resolver m_resolver;
    Permission m_permission;
    Batch m_batch;
    Entries m_requested;

    std::unique_ptr<Object> m_object;

    uint64_t m_generation = 0;
    bool m_started = false;
    bool m_done = false;
};
