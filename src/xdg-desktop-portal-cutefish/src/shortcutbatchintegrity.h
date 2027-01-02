// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "shortcutapprovalbatch.h"
#include "shortcutrequestparser.h"

#include <cstddef>

class ShortcutBatchIntegrity
{
public:
    using Entries = ShortcutRequestParser::Entries;
    using Batch = ShortcutApprovalBatch;

    static bool matches(
            const Entries &requested,
            const Batch &approved)
    {
        if (requested.empty() ||
            requested.size() > ShortcutPresentation::maxEntries ||
            !approved.sealed() ||
            approved.size() != requested.size())
            return false;

        for (std::size_t i = 0;
                i < requested.size(); ++i) {
            const auto *item = approved.item(i);

            if (!item)
                return false;

            const auto &expected = requested[i];
            const auto &actual = item->entry;

            if (actual.id != expected.id ||
                actual.description != expected.description)
                return false;
        }

        return true;
    }
};
