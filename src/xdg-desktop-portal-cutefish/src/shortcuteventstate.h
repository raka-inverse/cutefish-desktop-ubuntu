// SPDX-License-Identifier: BSD-3-Clause
#pragma once
#include <cstdint>
#include <map>
#include <string>

// One instance per live session, never shared by sessions reusing a path.
// The caller checks sender, destination and binding membership first.
class ShortcutEventState
{
    struct Edge {
        uint64_t timestamp;
        bool pressed;
    };
    std::map<std::string, Edge> m_edges;
public:
    bool accepts(const std::string &id, bool pressed, uint64_t timestamp) const
    {
        if (id.empty() || id.size() > 256 || id.find('\0') != std::string::npos)
            return false;
        const auto it = m_edges.find(id);
        if (it == m_edges.end())
            return pressed && m_edges.size() < 8;
        // Press and release can fall in the same millisecond.
        return timestamp >= it->second.timestamp && pressed != it->second.pressed;
    }

    // Advance only after the directed signal was successfully queued.
    bool delivered(const std::string &id, bool pressed, uint64_t timestamp)
    {
        if (!accepts(id, pressed, timestamp))
            return false;
        m_edges.insert_or_assign(id, Edge{timestamp, pressed});
        return true;
    }

    bool active(const std::string &id) const
    {
        const auto it = m_edges.find(id);
        return it != m_edges.end() && it->second.pressed;
    }
};
