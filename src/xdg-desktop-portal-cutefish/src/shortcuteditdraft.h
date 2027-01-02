// SPDX-License-Identifier: BSD-3-Clause
#pragma once
#include "shortcutconfigurationprovider.h"

class ShortcutEditDraft
{
public:
    using Draft = ShortcutConfigurationDraft;
    using Batch = ShortcutApprovalBatch;

    static std::optional<Draft> restore(const Batch &batch)
    {
        if (!batch.sealed() || batch.empty() ||
            batch.size() > ShortcutPresentation::maxEntries)
            return {};
        Draft::Entries entries;
        for (std::size_t i = 0; i < batch.size(); ++i) {
            const auto *item = batch.item(i);
            if (!item)
                return {};
            entries.push_back({item->entry.id, item->entry.description, std::nullopt});
        }
        Draft draft;
        if (!draft.begin(std::move(entries)))
            return {};
        for (std::size_t i = 0; i < batch.size(); ++i) {
            const auto &item = *batch.item(i);
            const auto &e = item.entry;
            if (!draft.assign(i, {e.keycode, e.modifiers, e.keyLabel, item.snapshot}))
                return {};
        }
        return draft;
    }

    // Validate the dialog response before requesting permission.
    static bool changed(const Batch &before, const Batch &after)
    {
        if (!before.sealed() || before.size() != after.size() || !restore(after))
            return false;
        bool different = false;
        for (std::size_t i = 0; i < before.size(); ++i) {
            const auto *a = before.item(i);
            const auto *b = after.item(i);
            if (!a || !b || a->entry.id != b->entry.id ||
                a->entry.description != b->entry.description)
                return false;
            different |= a->entry.keycode != b->entry.keycode ||
                         a->entry.modifiers != b->entry.modifiers;
        }
        return different;
    }
};
