// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "shortcutapprovalbatch.h"
#include "shortcutrequestparser.h"
#include "shortcutresolver.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

class ShortcutBatchResolver
{
public:
    using Entries = ShortcutRequestParser::Entries;
    using Connection = ShortcutResolver::Connection;

    enum class Status {
        Success,
        NeedsConfiguration,
        Failed
    };

    using Callback = std::function<void(
            Status, std::optional<ShortcutApprovalBatch>)>;

    using OwnerCheck =
            std::function<bool(const std::string &)>;

    ShortcutBatchResolver(Connection *bus, OwnerCheck check)
        : m_resolver(bus)
        , m_check(std::move(check))
    {
    }

    ~ShortcutBatchResolver()
    {
        cancel();
    }

    ShortcutBatchResolver(
            const ShortcutBatchResolver &) = delete;

    ShortcutBatchResolver &operator=(
            const ShortcutBatchResolver &) = delete;

    bool start(std::string owner,
               Entries entries,
               Callback callback)
    {
        if (m_busy || !callback || !m_check ||
            owner.empty() || owner.front() != ':' ||
            entries.empty() ||
            entries.size() > ShortcutPresentation::maxEntries)
            return false;

        if (!m_check(owner))
            return false;

        m_owner = std::move(owner);
        m_entries = std::move(entries);
        m_callback = std::move(callback);
        m_batch = ShortcutApprovalBatch{};
        m_index = 0;
        m_busy = true;
        ++m_generation;

        for (const auto &entry : m_entries) {
            if (!entry.preferredTrigger) {
                finish(Status::NeedsConfiguration);
                return true;
            }
        }

        resolveNext();
        return true;
    }

    void cancel()
    {
        ++m_generation;
        m_busy = false;
        m_resolver.cancel();
        m_callback = {};
        m_entries.clear();
        m_owner.clear();
        m_batch = ShortcutApprovalBatch{};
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
            finish(Status::Failed);
            return;
        }

        if (m_index >= m_entries.size()) {
            if (!m_batch.seal()) {
                finish(Status::Failed);
                return;
            }

            finish(Status::Success);
            return;
        }

        const auto &entry = m_entries[m_index];

        if (!entry.preferredTrigger) {
            finish(Status::NeedsConfiguration);
            return;
        }

        const auto generation = m_generation;
        const std::weak_ptr<bool> alive = m_alive;

        const bool queued = m_resolver.resolve(
            m_owner,
            *entry.preferredTrigger,
            [this, alive, generation](
                    std::optional<ShortcutResolver::Result> result) {
                if (alive.expired() ||
                    generation != m_generation ||
                    !m_busy)
                    return;

                if (!result || m_index >= m_entries.size()) {
                    finish(Status::Failed);
                    return;
                }

                const auto &entry = m_entries[m_index];

                if (!m_batch.add(
                        {entry.id,
                         entry.description,
                         result->label,
                         result->keycode,
                         result->modifiers},
                        result->snapshot)) {
                    finish(Status::Failed);
                    return;
                }

                ++m_index;
                resolveNext();
            });

        if (!queued)
            finish(Status::Failed);
    }

    void finish(Status status)
    {
        if (!m_busy)
            return;

        m_busy = false;
        ++m_generation;

        auto callback = std::move(m_callback);

        std::optional<ShortcutApprovalBatch> result;

        if (status == Status::Success)
            result.emplace(std::move(m_batch));

        m_entries.clear();
        m_owner.clear();
        m_index = 0;
        m_batch = ShortcutApprovalBatch{};

        if (callback)
            callback(status, std::move(result));
    }

    ShortcutResolver m_resolver;
    OwnerCheck m_check;
    Callback m_callback;

    Entries m_entries;
    ShortcutApprovalBatch m_batch;

    std::string m_owner;
    std::size_t m_index = 0;
    uint64_t m_generation = 0;
    bool m_busy = false;

    std::shared_ptr<bool> m_alive =
            std::make_shared<bool>(true);
};
