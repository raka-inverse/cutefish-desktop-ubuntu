// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <cstdint>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

class ShortcutPresentation
{
public:
    struct Entry {
        std::string id;
        std::string description;
        std::string keyLabel;
        uint32_t keycode;
        uint32_t modifiers;
    };

    static constexpr std::size_t maxEntries = 8;
    static constexpr std::size_t maxDescription = 96;
    static constexpr std::size_t maxLabel = 64;
    static constexpr std::size_t maxSummary = 1024;

    static bool validText(std::string_view text, std::size_t limit)
    {
        if (text.empty() || text.size() > limit)
            return false;

        if (text.find_first_not_of(' ') == std::string_view::npos)
            return false;

        for (const unsigned char c : text) {
            if (c < 0x20 || c == 0x7f)
                return false;
        }

        // Reject Unicode directional overrides and isolates.
        for (std::size_t i = 0; i + 2 < text.size(); ++i) {
            const auto a = static_cast<unsigned char>(text[i]);
            const auto b = static_cast<unsigned char>(text[i + 1]);
            const auto c = static_cast<unsigned char>(text[i + 2]);

            if (a == 0xe2 && b == 0x80 &&
                ((c >= 0xaa && c <= 0xae) ||
                 c == 0x8e || c == 0x8f ||
                 c == 0xa8 || c == 0xa9))
                return false;

            if (a == 0xe2 && b == 0x81 &&
                c >= 0xa6 && c <= 0xa9)
                return false;
        }

        return true;
    }

    bool add(const Entry &entry)
    {
        if (m_entries.size() >= maxEntries)
            return false;

        if (!validText(entry.id, 256) ||
            !validText(entry.description, maxDescription) ||
            !validText(entry.keyLabel, maxLabel))
            return false;

        if (entry.keycode == 0 || entry.keycode > 767)
            return false;

        if ((entry.modifiers & ~uint32_t(15)) != 0)
            return false;

        const auto key =
                std::make_pair(entry.keycode, entry.modifiers);

        if (m_ids.contains(entry.id) || m_keys.contains(key))
            return false;

        const std::string line =
                entry.keyLabel + "  —  " + entry.description;

        const auto size = m_summary.size() +
                (m_summary.empty() ? 0 : 1) + line.size();

        if (size > maxSummary)
            return false;

        if (!m_summary.empty())
            m_summary += '\n';

        m_summary += line;
        m_ids.insert(entry.id);
        m_keys.insert(key);
        m_entries.push_back(entry);

        return true;
    }

    const std::string &summary() const
    {
        return m_summary;
    }

    const std::vector<Entry> &entries() const
    {
        return m_entries;
    }

    bool empty() const
    {
        return m_entries.empty();
    }

private:
    std::vector<Entry> m_entries;
    std::set<std::string> m_ids;
    std::set<std::pair<uint32_t, uint32_t>> m_keys;
    std::string m_summary;
};
