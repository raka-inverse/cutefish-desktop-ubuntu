// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "shortcutpresentation.h"

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

class ShortcutApprovalBatch
{
public:
    using Entry = ShortcutPresentation::Entry;

    struct Item {
        Entry entry;
        std::string snapshot;
    };

    bool add(const Entry &entry, const std::string &snapshot)
    {
        if (m_sealed)
            return false;

        if (!ShortcutPresentation::validText(snapshot, 256))
            return false;

        if (!snapshot.starts_with("v1:"))
            return false;

        if (!m_presentation.add(entry))
            return false;

        m_items.push_back({entry, snapshot});
        return true;
    }

    bool seal()
    {
        if (m_sealed || m_items.empty())
            return false;

        m_sealed = true;
        return true;
    }

    bool sealed() const
    {
        return m_sealed;
    }

    bool empty() const
    {
        return m_items.empty();
    }

    std::size_t size() const
    {
        return m_items.size();
    }

    const std::string &summary() const
    {
        return m_presentation.summary();
    }

    const Item *item(std::size_t index) const
    {
        if (!m_sealed || index >= m_items.size())
            return nullptr;

        return &m_items[index];
    }

private:
    ShortcutPresentation m_presentation;
    std::vector<Item> m_items;
    bool m_sealed = false;
};
