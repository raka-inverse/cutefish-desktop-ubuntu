// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "globalshortcutssessionportal.h"
#include "shortcutbindrequest.h"

#include <systemd/sd-bus.h>

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

class GlobalShortcutsBindPortal
    : public GlobalShortcutsSessionPortal
{
public:
    using Request = ShortcutBindRequest;
    using Batch = ShortcutApprovalBatch;
    using Parser = ShortcutRequestParser;
    using Compositor = cutefish::portal::CompositorOwner;
    using Services = cutefish::portal::ServicesOwner;

    explicit GlobalShortcutsBindPortal(Connection *bus)
        : GlobalShortcutsSessionPortal(
              bus,
              [this](Session &session) {
                  sessionClosed(session);
              })
    {
    }

    ~GlobalShortcutsBindPortal() override
    {
        shutdown();
        cancelAllRequests();
    }

    GlobalShortcutsBindPortal(
            const GlobalShortcutsBindPortal &) = delete;

    GlobalShortcutsBindPortal &operator=(
            const GlobalShortcutsBindPortal &) = delete;

    std::size_t pendingRequests() const
    {
        return m_requests.size();
    }

protected:
    virtual std::shared_ptr<ShortcutConfigurationProvider>
    createConfigurationProvider()
    {
        return {};
    }

    static std::string lookupOwner(
            Connection *bus, const char *service)
    {
        if (!bus || !bus->bus() || !service)
            return {};

        sd_bus_creds *raw = nullptr;

        if (sd_bus_get_name_creds(
                bus->bus(),
                service,
                SD_BUS_CREDS_UNIQUE_NAME,
                &raw) < 0)
            return {};

        const std::unique_ptr<sd_bus_creds,
                decltype(&sd_bus_creds_unref)> credentials(
                    raw, sd_bus_creds_unref);

        const char *owner = nullptr;

        if (sd_bus_creds_get_unique_name(
                credentials.get(), &owner) < 0 ||
            !owner || owner[0] != ':')
            return {};

        return owner;
    }

    void bindShortcuts(MethodCall &call) final
    {
        if (!authorizeFrontend(call))
            return;

        ObjectPath handle;
        ObjectPath sessionHandle;
        Parser::WireList shortcuts;
        std::string parentWindow;
        VariantMap options;

        if (!call.read(handle, sessionHandle,
                       shortcuts, parentWindow, options)) {
            call.replyError(
                "org.freedesktop.DBus.Error.InvalidArgs",
                "Invalid BindShortcuts arguments");
            return;
        }

        if (!validRequestPath(handle.path) ||
            !Manager::validSessionPath(sessionHandle.path) ||
            parentWindow.size() > 1024 ||
            m_requests.contains(handle.path)) {
            call.reply(uint32_t(2), VariantMap{});
            return;
        }

        const auto sender = call.message().sender();

        auto *session = findSession(
                sessionHandle.path, sender);

        if (!session ||
            session->state().state() !=
                GlobalShortcutState::State::Created ||
            hasPendingRequest(session) ||
            registrationPending(sessionHandle.path)) {
            call.reply(uint32_t(2), VariantMap{});
            return;
        }

        auto entries = Parser::parse(shortcuts);

        if (!entries) {
            call.reply(uint32_t(2), VariantMap{});
            return;
        }

        const auto compositorOwner =
                lookupOwner(m_bus, Compositor::service);

        const auto servicesOwner =
                lookupOwner(m_bus, Services::service);

        if (compositorOwner.empty() || servicesOwner.empty()) {
            call.reply(uint32_t(2), VariantMap{});
            return;
        }

        auto request = std::make_shared<Request>(
            m_bus,
            call,
            session,
            handle.path,
            parentWindow,
            [this](std::shared_ptr<Request> approved,
                   Batch batch) {
                registerApproved(
                    std::move(approved),
                    std::move(batch));
            },
            [this](Request *finished) {
                requestFinished(finished);
            });

        auto provider = createConfigurationProvider();

        if (provider &&
            !request->setConfigurationProvider(
                std::move(provider))) {
            call.reply(uint32_t(2), VariantMap{});
            return;
        }

        const auto inserted =
                m_requests.emplace(handle.path, request);

        if (!inserted.second) {
            call.reply(uint32_t(2), VariantMap{});
            return;
        }

        if (!request->start(
                std::move(*entries),
                compositorOwner,
                servicesOwner)) {
            request->finish(2);
        }
    }

    // Registration is added in the next patch.
    // Fail closed until the transaction is implemented.
    virtual void registerApproved(
            std::shared_ptr<Request> request,
            Batch)
    {
        request->finish(2);
    }

    virtual void bindingRequestFinished(Request *)
    {
    }

    virtual bool registrationPending(
            const std::string &) const
    {
        return false;
    }

    virtual void releaseBindings(Session &)
    {
    }

    void cancelAllRequests()
    {
        std::vector<std::shared_ptr<Request>> pending;

        pending.reserve(m_requests.size());

        for (const auto &[path, request] : m_requests)
            pending.push_back(request);

        for (const auto &request : pending)
            request->cancel();
    }

private:
    bool hasPendingRequest(const Session *session) const
    {
        for (const auto &[path, request] : m_requests) {
            if (!request->done() &&
                request->session() == session)
                return true;
        }

        return false;
    }

    void requestFinished(Request *request)
    {
        if (!request)
            return;

        const auto it = m_requests.find(request->path());

        if (it != m_requests.end() &&
            it->second.get() == request) {
            bindingRequestFinished(request);
            m_requests.erase(it);
        }
    }

    void sessionClosed(Session &session)
    {
        std::vector<std::shared_ptr<Request>> pending;

        for (const auto &[path, request] : m_requests) {
            if (request->session() == &session)
                pending.push_back(request);
        }

        for (const auto &request : pending)
            request->cancel();

        releaseBindings(session);
    }

    std::map<std::string, std::shared_ptr<Request>> m_requests;
};
