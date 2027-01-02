// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "shortcutapprovalbatch.h"

#include <cstddef>
#include <cstdint>
#include <utility>

class ShortcutRegistrationState
{
public:
    enum class Phase {
        Idle,
        Registering,
        RollingBack,
        Committed,
        Failed
    };

    using Batch = ShortcutApprovalBatch;
    using Item = Batch::Item;

    bool begin(Batch batch)
    {
        if (m_phase != Phase::Idle ||
            !batch.sealed() || batch.empty())
            return false;

        m_batch = std::move(batch);
        m_index = 0;
        m_pending = false;
        ++m_generation;
        m_phase = Phase::Registering;

        return true;
    }

    const Item *next()
    {
        if (m_phase != Phase::Registering ||
            m_pending || m_index >= m_batch.size())
            return nullptr;

        const auto *item = m_batch.item(m_index);

        if (!item)
            return nullptr;

        m_pending = true;
        ++m_generation;

        return item;
    }

    bool acknowledge(uint64_t generation, bool success)
    {
        if (m_phase != Phase::Registering ||
            !m_pending ||
            generation != m_generation)
            return false;

        m_pending = false;

        if (!success) {
            beginRollback();
            return true;
        }

        ++m_index;

        if (m_index == m_batch.size())
            m_phase = Phase::Committed;

        return true;
    }

    bool beginRollback()
    {
        if (m_phase != Phase::Registering &&
            m_phase != Phase::Committed)
            return false;

        ++m_generation;
        m_pending = false;
        m_phase = Phase::RollingBack;

        return true;
    }

    bool rollbackFinished(uint64_t generation)
    {
        if (m_phase != Phase::RollingBack ||
            generation != m_generation)
            return false;

        m_phase = Phase::Failed;
        return true;
    }

    Phase phase() const
    {
        return m_phase;
    }

    bool pending() const
    {
        return m_pending;
    }

    std::size_t registered() const
    {
        return m_index;
    }

    uint64_t generation() const
    {
        return m_generation;
    }

    const Batch &batch() const
    {
        return m_batch;
    }

private:
    Batch m_batch;

    Phase m_phase = Phase::Idle;

    std::size_t m_index = 0;
    uint64_t m_generation = 0;
    bool m_pending = false;
};
