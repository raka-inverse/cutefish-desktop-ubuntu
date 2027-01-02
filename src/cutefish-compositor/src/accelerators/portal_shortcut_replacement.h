// SPDX-License-Identifier: BSD-3-Clause
#pragma once
#include "portal_shortcut_registry.h"
#include <tuple>

namespace cutefish::accelerators {
struct PortalShortcutReplacement {
    using Registry = PortalShortcutRegistry;
    using Bindings = std::vector<Registry::Binding>;
    // id, previous key and mask, new key and mask, approved new snapshot
    using Rows = std::vector<std::tuple<std::string, uint32_t, uint32_t,
                                        uint32_t, uint32_t, std::string>>;

    template<class Check>
    static bool apply(Registry &registry, const std::string &session,
                      const Rows &rows, Check check, Bindings &released)
    {
        if (session.empty() || session.size() > 512 || rows.empty() || rows.size() > 8)
            return false;
        Bindings before, after;
        for (const auto &[id, oldCode, oldMask, code, mask, snapshot] : rows) {
            if (id.empty() || id.size() > 256 || snapshot.empty() ||
                snapshot.size() > 256 || !code || code > 767 || (mask & ~15u) ||
                !check(code, mask, snapshot))
                return false;
            before.push_back({session, id, oldCode, oldMask});
            after.push_back({session, id, code, mask});
        }
        return registry.replaceSession(session, before, after, released);
    }
};
}
