// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "accelerators/accelerator.h"

namespace cutefish::accelerators {

class PortalShortcutLabel
{
public:
    static std::string format(uint32_t modifiers,
                              std::string_view key,
                              bool commandMode)
    {
        constexpr uint32_t allowed =
                ShiftDown | ControlDown | AltDown | MetaDown;

        if ((modifiers & ~allowed) != 0)
            return {};

        if (key.empty() || key.size() > 32)
            return {};

        for (const unsigned char c : key) {
            if (c < 0x20 || c == 0x7f)
                return {};
        }

        std::string result;

        const auto append = [&result](std::string_view value) {
            if (!result.empty())
                result += " + ";
            result += value;
        };

        if (commandMode) {
            if (modifiers & ControlDown)
                append("Control");

            if (modifiers & AltDown)
                append("Option");

            if (modifiers & ShiftDown)
                append("Shift");

            if (modifiers & MetaDown)
                append("Command");
        } else {
            if (modifiers & ControlDown)
                append("Ctrl");

            if (modifiers & AltDown)
                append("Alt");

            if (modifiers & ShiftDown)
                append("Shift");

            if (modifiers & MetaDown)
                append("Meta");
        }

        if (key == "space")
            append("Space");
        else if (key == "Return")
            append("Enter");
        else if (key == "Escape")
            append("Esc");
        else if (key == "BackSpace")
            append("Backspace");
        else
            append(key);

        return result;
    }
};

} // namespace cutefish::accelerators
