// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace cutefish::accelerators {

class PortalShortcutSnapshot
{
public:
    static std::string create(
            uint32_t keycode,
            uint32_t modifiers,
            uint32_t keysym,
            bool commandMode,
            std::string_view label)
    {
        if (keycode == 0 || keycode > 767 ||
            keysym == 0 || (modifiers & ~uint32_t(15)) != 0)
            return {};

        if (label.empty() || label.size() > 64)
            return {};

        for (const unsigned char c : label) {
            if (c < 0x20 || c == 0x7f)
                return {};
        }

        std::string result = "v1:";
        result += std::to_string(keycode);
        result += ':';
        result += std::to_string(modifiers);
        result += ':';
        result += std::to_string(keysym);
        result += ':';
        result += commandMode ? "command:" : "pc:";
        result += label;

        return result;
    }

    static bool matches(
            std::string_view approved,
            std::string_view current)
    {
        return !approved.empty() &&
               !current.empty() &&
               approved == current;
    }
};

} // namespace cutefish::accelerators
