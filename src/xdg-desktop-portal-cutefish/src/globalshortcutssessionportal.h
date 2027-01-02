// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "frontendowner.h"
#include "globalshortcutsinterface.h"
#include "globalshortcutssessionmanager.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

class GlobalShortcutsSessionPortal
    : public GlobalShortcutsInterface
{
public:
    using Session = GlobalShortcutsSession;
    using Manager = GlobalShortcutsSessionManager;
    using Frontend = cutefish::portal::FrontendOwner;
    using ObjectPath = cutefish::base::dbus::ObjectPath;
    using Variant = cutefish::base::dbus::Variant;
    using VariantMap = cutefish::base::dbus::VariantMap;
    using NameWatch = cutefish::base::dbus::NameWatch;

    explicit GlobalShortcutsSessionPortal(
            Connection *bus, Manager::Cleanup cleanup)
        : GlobalShortcutsInterface(bus)
        , m_sessions(bus, std::move(cleanup))
    {
        if (bus) {
            m_frontendWatch = bus->watchName(
                Frontend::service,
                [this](const std::string &owner) {
                    frontendChanged(owner);
                });
        }
    }

    ~GlobalShortcutsSessionPortal() override = default;

    void shutdown()
    {
        if (m_shutdown)
            return;

        m_shutdown = true;
        m_frontendWatch = NameWatch{};
        m_frontendOwner.clear();
        m_sessions.closeAll();
    }

    static bool validRequestPath(const std::string &path)
    {
        constexpr std::string_view prefix =
                "/org/freedesktop/portal/desktop/request/";

        if (!path.starts_with(prefix) ||
            path.size() <= prefix.size() ||
            path.size() > 512 ||
            path.back() == '/' ||
            path.find("//") != std::string::npos)
            return false;

        for (const unsigned char c : path) {
            if ((c >= 'a' && c <= 'z') ||
                (c >= 'A' && c <= 'Z') ||
                (c >= '0' && c <= '9') ||
                c == '_' || c == '/')
                continue;

            return false;
        }

        return true;
    }

protected:
    bool authorizeFrontend(MethodCall &call)
    {
        const auto sender = call.message().sender();

        if (m_shutdown || !m_bus || !m_bus->bus() ||
            !Frontend::authorize(m_bus->bus(), sender)) {
            call.replyError(
                "org.freedesktop.DBus.Error.AccessDenied",
                "Unauthorized desktop portal frontend");
            return false;
        }

        if (m_frontendOwner != sender) {
            m_sessions.closeAll();
            m_frontendOwner = sender;
        }

        return true;
    }

    Session *frontendSession(const std::string &path) const
    {
        return findSession(path, m_frontendOwner);
    }

    Session *findSession(const std::string &path,
                         const std::string &sender) const
    {
        if (m_shutdown || sender != m_frontendOwner)
            return nullptr;

        return m_sessions.find(path, sender);
    }

    void createSession(MethodCall &call) final
    {
        if (!authorizeFrontend(call))
            return;

        ObjectPath handle;
        ObjectPath sessionHandle;
        std::string appId;
        VariantMap options;

        if (!call.read(handle, sessionHandle, appId, options)) {
            call.replyError(
                "org.freedesktop.DBus.Error.InvalidArgs",
                "Invalid CreateSession arguments");
            return;
        }

        if (!validRequestPath(handle.path) ||
            !Manager::validSessionPath(sessionHandle.path) ||
            !ShortcutPresentation::validText(appId, 255)) {
            call.reply(uint32_t(2), VariantMap{});
            return;
        }

        const auto sender = call.message().sender();

        auto *session = m_sessions.create(
                sender, appId, sessionHandle.path);

        if (!session) {
            call.reply(uint32_t(2), VariantMap{});
            return;
        }

        if (!Frontend::ownsName(m_bus->bus(), sender)) {
            session->close();
            call.reply(uint32_t(2), VariantMap{});
            return;
        }

        const auto &path = session->path();
        const auto sessionId = path.substr(path.rfind('/') + 1);

        call.reply(
            uint32_t(0),
            VariantMap{{"session_id", Variant(sessionId)}});
    }

private:
    void frontendChanged(const std::string &owner)
    {
        if (m_shutdown || owner == m_frontendOwner)
            return;

        // Ignore an obsolete notification if the active frontend
        // still owns the well-known name.
        if (!m_frontendOwner.empty() &&
            Frontend::ownsName(m_bus->bus(), m_frontendOwner))
            return;

        m_sessions.closeAll();
        m_frontendOwner.clear();

        // A new owner is authorized on its first method call.
    }

    Manager m_sessions;
    std::string m_frontendOwner;
    bool m_shutdown = false;
    NameWatch m_frontendWatch;
};
