// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "accelerators/accelerator.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include <xkbcommon/xkbcommon.h>

namespace cutefish::accelerators {

class PortalTriggerParser
{
public:
    struct Trigger {
        uint32_t keysym;
        uint32_t modifiers;
    };

    static std::optional<Trigger> parse(
            std::string_view text)
    {
        if (text.empty() || text.size() > 128)
            return std::nullopt;

        uint32_t modifiers = 0;

        while (true) {
            const auto separator = text.find('+');

            if (separator == std::string_view::npos)
                break;

            const auto token = text.substr(0, separator);

            uint32_t flag = 0;

            if (token == "CTRL")
                flag = ControlDown;
            else if (token == "ALT")
                flag = AltDown;
            else if (token == "SHIFT")
                flag = ShiftDown;
            else if (token == "LOGO")
                flag = MetaDown;
            else
                return std::nullopt;

            if (modifiers & flag)
                return std::nullopt;

            modifiers |= flag;
            text.remove_prefix(separator + 1);
        }

        if (text.empty() || text.size() > 64)
            return std::nullopt;

        for (const unsigned char c : text) {
            if ((c >= 'a' && c <= 'z') ||
                (c >= 'A' && c <= 'Z') ||
                (c >= '0' && c <= '9') ||
                c == '_')
                continue;

            return std::nullopt;
        }

        const std::string key(text);

        const auto keysym = xkb_keysym_from_name(
                key.c_str(), XKB_KEYSYM_NO_FLAGS);

        if (keysym == XKB_KEY_NoSymbol ||
            keysym == XKB_KEY_VoidSymbol)
            return std::nullopt;

        return Trigger{
            xkb_keysym_to_lower(keysym),
            modifiers
        };
    }
};

} // namespace cutefish::accelerators
