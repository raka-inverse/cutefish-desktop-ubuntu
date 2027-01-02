// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "shortcutconfigurationdraft.h"
#include "shortcutresolver.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

class ShortcutPreferredResolver
{
public:
    using Draft = ShortcutConfigurationDraft;
    using Entries = Draft::Entries;
    using Connection = ShortcutResolver::Connection;

    using OwnerCheck =
        std::function<bool(const std::string &)>;

    using Callback =
        std::function<void(std::optional<Draft>)>;

    ShortcutPreferredResolver(
            Connection *bus, OwnerCheck check)
        : m_resolver(bus)
        , m_check(std::move(check))
    {
    }

    ~ShortcutPreferredResolver()
    {
        m_alive.reset();
        cancel();
    }

    ShortcutPreferredResolver(
        const ShortcutPreferredResolver &) = delete;

    ShortcutPreferredResolver &operator=(
        const ShortcutPreferredResolver &) = delete;

    bool start(std::string owner,
               Entries entries,
               Callback callback)
    {
        if (m_busy || !callback || !m_check ||
            owner.empty() || owner.front() != ':')
            return false;

        if (!m_check(owner))
            return false;

        Draft draft;

        if (!draft.begin(std::move(entries)))
            return false;

        m_draft = std::move(draft);
        m_owner = std::move(owner);
        m_callback = std::move(callback);
        m_index = 0;
        m_busy = true;
        ++m_generation;

        resolveNext();

        return true;
    }

    void cancel()
    {
        ++m_generation;

        m_busy = false;
        m_resolver.cancel();
        m_callback = {};
        m_draft.cancel();
        m_owner.clear();
        m_index = 0;
    }

    bool busy() const
    {
        return m_busy;
    }

private:
    void resolveNext()
    {
        if (!m_busy)
            return;

        if (!m_check(m_owner)) {
            finish(false);
            return;
        }

        while (m_index < m_draft.size()) {
            const auto *entry = m_draft.entry(m_index);

            if (!entry) {
                finish(false);
                return;
            }

            if (entry->preferredTrigger)
                break;

            ++m_index;
        }

        if (m_index >= m_draft.size()) {
            finish(true);
            return;
        }

        const auto *entry = m_draft.entry(m_index);

        const auto generation = m_generation;
        const auto index = m_index;

        const std::weak_ptr<bool> alive = m_alive;

        const bool queued = m_resolver.resolveDetailed(
            m_owner,
            *entry->preferredTrigger,
            [this, alive, generation, index](
                    std::optional<ShortcutResolver::Result> result,
                    bool unavailable) {
                if (alive.expired() ||
                    generation != m_generation ||
                    !m_busy ||
                    index != m_index)
                    return;

                if (!m_check(m_owner)) {
                    finish(false);
                    return;
                }

                if (!result && !unavailable) {
                    finish(false);
                    return;
                }

                // Only validated results can enter the draft.
                // Unavailable or duplicate combinations remain
                // unassigned for manual configuration.
                if (result) {
                    Draft::Result value{
                        result->keycode,
                        result->modifiers,
                        std::move(result->label),
                        std::move(result->snapshot)
                    };

                    if (!RecordedShortcutValidator::validResult(value)) {
                        finish(false);
                        return;
                    }

                    m_draft.assign(index, std::move(value));
                }

                ++m_index;
                resolveNext();
            });

        if (!queued)
            finish(false);
    }

    void finish(bool success)
    {
        if (!m_busy)
            return;

        m_busy = false;
        ++m_generation;

        auto callback = std::move(m_callback);

        std::optional<Draft> result;

        if (success)
            result.emplace(std::move(m_draft));

        m_draft = Draft{};
        m_owner.clear();
        m_index = 0;

        if (callback)
            callback(std::move(result));
    }

    ShortcutResolver m_resolver;
    OwnerCheck m_check;
    Callback m_callback;

    Draft m_draft;
    std::string m_owner;

    std::size_t m_index = 0;
    uint64_t m_generation = 0;
    bool m_busy = false;

    std::shared_ptr<bool> m_alive =
        std::make_shared<bool>(true);
};
