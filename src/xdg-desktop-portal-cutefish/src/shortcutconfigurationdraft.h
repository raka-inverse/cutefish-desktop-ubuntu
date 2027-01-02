// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "recordedshortcutvalidator.h"
#include "shortcutapprovalbatch.h"
#include "shortcutrequestparser.h"

#include <cstddef>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

class ShortcutConfigurationDraft
{
public:
    using Entries = ShortcutRequestParser::Entries;
    using Entry = ShortcutRequestParser::Entry;
    using Result = RecordedShortcutValidator::Result;
    using Batch = ShortcutApprovalBatch;

    bool begin(Entries entries)
    {
        if (m_active ||
            entries.empty() ||
            entries.size() > ShortcutPresentation::maxEntries)
            return false;

        std::set<std::string> ids;

        for (const auto &entry : entries) {
            if (!ShortcutPresentation::validText(
                        entry.id, 256) ||
                !ShortcutPresentation::validText(
                        entry.description,
                        ShortcutPresentation::maxDescription))
                return false;

            if (!ids.insert(entry.id).second)
                return false;

            if (entry.preferredTrigger &&
                !ShortcutPresentation::validText(
                        *entry.preferredTrigger,
                        ShortcutRequestParser::maxTrigger))
                return false;
        }

        m_entries = std::move(entries);

        m_results.assign(
            m_entries.size(), std::nullopt);

        m_active = true;

        return true;
    }

    bool assign(std::size_t index, Result result)
    {
        if (!m_active ||
            index >= m_entries.size() ||
            !RecordedShortcutValidator::validResult(result))
            return false;

        for (std::size_t i = 0; i < m_results.size(); ++i) {
            if (i == index || !m_results[i])
                continue;

            if (m_results[i]->keycode == result.keycode &&
                m_results[i]->modifiers == result.modifiers)
                return false;
        }

        m_results[index] = std::move(result);

        return true;
    }

    bool clearAssignment(std::size_t index)
    {
        if (!m_active || index >= m_results.size())
            return false;

        m_results[index].reset();

        return true;
    }

    const Entry *entry(std::size_t index) const
    {
        if (!m_active || index >= m_entries.size())
            return nullptr;

        return &m_entries[index];
    }

    const Result *assignment(std::size_t index) const
    {
        if (!m_active ||
            index >= m_results.size() ||
            !m_results[index])
            return nullptr;

        return &*m_results[index];
    }

    std::optional<std::size_t> nextUnassigned() const
    {
        if (!m_active)
            return std::nullopt;

        for (std::size_t i = 0; i < m_results.size(); ++i) {
            if (!m_results[i])
                return i;
        }

        return std::nullopt;
    }

    bool complete() const
    {
        return m_active && !nextUnassigned().has_value();
    }

    std::optional<Batch> build() const
    {
        if (!complete())
            return std::nullopt;

        Batch batch;

        for (std::size_t i = 0; i < m_entries.size(); ++i) {
            const auto &entry = m_entries[i];
            const auto &result = *m_results[i];

            if (!batch.add(
                    {entry.id,
                     entry.description,
                     result.label,
                     result.keycode,
                     result.modifiers},
                    result.snapshot))
                return std::nullopt;
        }

        if (!batch.seal())
            return std::nullopt;

        return batch;
    }

    void cancel()
    {
        m_active = false;
        m_results.clear();
        m_entries.clear();
    }

    bool active() const
    {
        return m_active;
    }

    std::size_t size() const
    {
        return m_entries.size();
    }

private:
    Entries m_entries;
    std::vector<std::optional<Result>> m_results;
    bool m_active = false;
};
