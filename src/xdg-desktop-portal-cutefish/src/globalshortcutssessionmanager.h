// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "globalshortcutssession.h"

#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

class GlobalShortcutsSessionManager
{
public:
    using Session = GlobalShortcutsSession;
    using Connection = Session::Connection;
    using Cleanup = std::function<void(Session &)>;

    static constexpr std::size_t maxSessions = 64;

    explicit GlobalShortcutsSessionManager(
            Connection *bus, Cleanup cleanup)
        : m_bus(bus)
        , m_cleanup(std::move(cleanup))
    {
    }

    ~GlobalShortcutsSessionManager()
    {
        m_alive.reset();
        m_sessions.clear();
    }

    GlobalShortcutsSessionManager(
            const GlobalShortcutsSessionManager &) = delete;

    GlobalShortcutsSessionManager &operator=(
            const GlobalShortcutsSessionManager &) = delete;

    static bool validSessionPath(const std::string &path)
    {
        constexpr std::string_view prefix =
                "/org/freedesktop/portal/desktop/session/";

        if (!path.starts_with(prefix) ||
            path.size() > 512 ||
            path.size() == prefix.size())
            return false;

        if (path.back() == '/' ||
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

    Session *create(const std::string &owner,
                    const std::string &appId,
                    const std::string &path)
    {
        if (!m_bus || !m_cleanup || m_closing)
            return nullptr;

        if (owner.empty() || owner.front() != ':' ||
            !ShortcutPresentation::validText(appId, 255) ||
            !validSessionPath(path))
            return nullptr;

        if (m_sessions.size() >= maxSessions ||
            m_sessions.contains(path))
            return nullptr;

        auto session = std::make_unique<Session>(
                m_bus, owner, appId, path,
                [this](Session *closed) {
                    sessionClosed(closed);
                });

        auto [it, inserted] =
                m_sessions.emplace(path, std::move(session));

        if (!inserted)
            return nullptr;

        if (!it->second->exportObject()) {
            m_sessions.erase(it);
            return nullptr;
        }

        if (!it->second->belongsTo(owner))
            return nullptr;

        return it->second.get();
    }

    Session *find(const std::string &path,
                  const std::string &sender) const
    {
        const auto it = m_sessions.find(path);

        if (it == m_sessions.end() ||
            !it->second->belongsTo(sender))
            return nullptr;

        return it->second.get();
    }

    void closeAll()
    {
        if (m_closing)
            return;

        m_closing = true;

        for (auto &[path, session] : m_sessions)
            session->close();

        m_closing = false;
    }

    std::size_t size() const
    {
        return m_sessions.size();
    }

private:
    void sessionClosed(Session *session)
    {
        if (!session)
            return;

        const auto path = session->path();

        const auto it = m_sessions.find(path);

        if (it == m_sessions.end() ||
            it->second.get() != session)
            return;

        if (m_cleanup)
            m_cleanup(*session);

        later(m_alive, [this, path, session] {
            const auto current = m_sessions.find(path);

            if (current != m_sessions.end() &&
                current->second.get() == session)
                m_sessions.erase(current);
        });
    }

    Connection *m_bus;
    Cleanup m_cleanup;

    std::map<std::string, std::unique_ptr<Session>> m_sessions;

    bool m_closing = false;

    std::shared_ptr<bool> m_alive =
            std::make_shared<bool>(true);
};
