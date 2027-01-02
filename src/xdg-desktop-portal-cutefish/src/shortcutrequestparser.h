// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "base/dbus_types.h"
#include "shortcutpresentation.h"

#include <cstddef>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

class ShortcutRequestParser
{
public:
    using VariantMap = cutefish::base::dbus::VariantMap;

    using WireEntry =
            std::tuple<std::string, VariantMap>;

    using WireList = std::vector<WireEntry>;

    struct Entry {
        std::string id;
        std::string description;
        std::optional<std::string> preferredTrigger;
    };

    using Entries = std::vector<Entry>;

    static constexpr std::size_t maxTrigger = 128;

    static std::optional<Entries> parse(
            const WireList &shortcuts)
    {
        if (shortcuts.empty() ||
            shortcuts.size() > ShortcutPresentation::maxEntries)
            return std::nullopt;

        Entries result;
        result.reserve(shortcuts.size());

        std::set<std::string> ids;

        for (const auto &[id, properties] : shortcuts) {
            if (!ShortcutPresentation::validText(id, 256))
                return std::nullopt;

            if (!ids.insert(id).second)
                return std::nullopt;

            const auto description =
                    properties.find("description");

            if (description == properties.end())
                return std::nullopt;

            const auto text =
                    description->second.get<std::string>();

            if (!text ||
                !ShortcutPresentation::validText(
                    *text,
                    ShortcutPresentation::maxDescription))
                return std::nullopt;

            Entry entry{id, *text, std::nullopt};

            const auto trigger =
                    properties.find("preferred_trigger");

            if (trigger != properties.end()) {
                const auto value =
                        trigger->second.get<std::string>();

                if (!value ||
                    !ShortcutPresentation::validText(
                        *value, maxTrigger))
                    return std::nullopt;

                entry.preferredTrigger = *value;
            }

            result.push_back(std::move(entry));
        }

        return result;
    }
};
