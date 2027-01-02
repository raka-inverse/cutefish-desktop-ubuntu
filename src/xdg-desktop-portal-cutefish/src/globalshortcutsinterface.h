// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "base/dbus.h"

#include <cstdint>

class GlobalShortcutsInterface
{
public:
    using Connection = cutefish::base::dbus::Connection;
    using MethodCall = cutefish::base::dbus::MethodCall;
    using Object = cutefish::base::dbus::Object;

    static constexpr const char *path =
            "/org/freedesktop/portal/desktop";

    static constexpr const char *interface =
            "org.freedesktop.impl.portal.GlobalShortcuts";

    explicit GlobalShortcutsInterface(Connection *bus)
        : m_bus(bus)
        , m_object(bus, path, interface)
    {
        m_object.addProperty("version", [] {
            return uint32_t(2);
        });

        m_object.addMethod(
            "CreateSession",
            "oosa{sv}",
            "ua{sv}",
            [this](MethodCall &call) {
                createSession(call);
            },
            {{"handle", "session_handle", "app_id", "options"},
             {"response", "results"}});

        m_object.addMethod(
            "BindShortcuts",
            "ooa(sa{sv})sa{sv}",
            "ua{sv}",
            [this](MethodCall &call) {
                bindShortcuts(call);
            },
            {{"handle", "session_handle", "shortcuts",
              "parent_window", "options"},
             {"response", "results"}});

        m_object.addMethod(
            "ListShortcuts",
            "oo",
            "ua{sv}",
            [this](MethodCall &call) {
                listShortcuts(call);
            },
            {{"handle", "session_handle"},
             {"response", "results"}});

        m_object.addMethod(
            "ConfigureShortcuts",
            "osa{sv}",
            "",
            [this](MethodCall &call) {
                configureShortcuts(call);
            },
            {{"session_handle", "parent_window", "options"},
             {}});

        m_object.addSignal(
            "Activated",
            "osta{sv}",
            {"session_handle", "shortcut_id",
             "timestamp", "options"});

        m_object.addSignal(
            "Deactivated",
            "osta{sv}",
            {"session_handle", "shortcut_id",
             "timestamp", "options"});

        m_object.addSignal(
            "ShortcutsChanged",
            "oa(sa{sv})",
            {"session_handle", "shortcuts"});
    }

    virtual ~GlobalShortcutsInterface() = default;

    GlobalShortcutsInterface(
            const GlobalShortcutsInterface &) = delete;

    GlobalShortcutsInterface &operator=(
            const GlobalShortcutsInterface &) = delete;

    bool publish()
    {
        return m_bus && m_object.publish();
    }

protected:
    virtual void createSession(MethodCall &call) = 0;
    virtual void bindShortcuts(MethodCall &call) = 0;
    virtual void listShortcuts(MethodCall &call) = 0;
    virtual void configureShortcuts(MethodCall &call) = 0;

    Connection *m_bus;
    Object m_object;
};
