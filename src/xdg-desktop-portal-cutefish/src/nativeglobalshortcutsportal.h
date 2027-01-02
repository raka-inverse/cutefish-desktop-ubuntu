// SPDX-License-Identifier: BSD-3-Clause
#pragma once
#include "globalshortcutseventportal.h"
#include "nativeshortcutconfigurationprovider.h"

// The caller owns the runtime and must keep it alive until portal teardown finishes.
class NativeGlobalShortcutsPortal : public GlobalShortcutsEventPortal
{
public:
    NativeGlobalShortcutsPortal(cutefish::base::dbus::Connection *bus,
            cutefish::base::EventLoop &loop, ShortcutRecordingRuntime &runtime)
        : GlobalShortcutsEventPortal(bus), m_nativeBus(bus), m_loop(loop), m_runtime(runtime) {}

protected:
    std::shared_ptr<ShortcutConfigurationProvider> createConfigurationProvider() override
    {
        return std::make_shared<NativeShortcutConfigurationProvider>(
            m_nativeBus, &m_loop, std::make_shared<NativeShortcutRecording>(m_runtime));
    }

private:
    cutefish::base::dbus::Connection *m_nativeBus;
    cutefish::base::EventLoop &m_loop;
    ShortcutRecordingRuntime &m_runtime;
};
