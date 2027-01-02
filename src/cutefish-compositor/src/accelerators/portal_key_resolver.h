// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <cstdint>
#include <optional>

#include <linux/input-event-codes.h>
#include <xkbcommon/xkbcommon.h>

namespace cutefish::accelerators {

class PortalKeyResolver
{
public:
    template<typename Lookup>
    static std::optional<uint32_t> resolve(
            uint32_t keysym,
            Lookup lookup)
    {
        if (keysym == XKB_KEY_NoSymbol)
            return std::nullopt;

        const auto expected = xkb_keysym_to_lower(keysym);

        std::optional<uint32_t> result;

        for (uint32_t code = 1; code <= KEY_MAX; ++code) {
            const auto symbol = lookup(code);

            if (symbol == XKB_KEY_NoSymbol)
                continue;

            if (xkb_keysym_to_lower(symbol) != expected)
                continue;

            if (result.has_value())
                return std::nullopt;

            result = code;
        }

        return result;
    }
};

} // namespace cutefish::accelerators
