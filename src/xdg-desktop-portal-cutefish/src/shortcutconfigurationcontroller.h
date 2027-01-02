// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "shortcutconfigurationdraft.h"
#include "recordedshortcutvalidator.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

class ShortcutConfigurationController
{
public:
    using Draft = ShortcutConfigurationDraft;
    using Validator = RecordedShortcutValidator;
    using Connection = Validator::Connection;
    using Batch = ShortcutApprovalBatch;
    using Result = Validator::Result;

    enum class Status {
        Assigned,
        Conflict,
        Rejected
    };

    using Callback = std::function<void(Status)>;

    explicit ShortcutConfigurationController(Connection *bus)
        : m_validator(bus)
    {
    }

    ~ShortcutConfigurationController()
    {
        m_alive.reset();
        cancel();
    }

    ShortcutConfigurationController(
        const ShortcutConfigurationController &) = delete;

    ShortcutConfigurationController &operator=(
        const ShortcutConfigurationController &) = delete;

    bool begin(const std::string &owner,
               Draft::Entries entries)
    {
        if (m_draft.active() ||
            owner.empty() ||
            owner.front() != ':')
            return false;

        if (!m_draft.begin(std::move(entries)))
            return false;

        m_owner = owner;
        ++m_generation;

        return true;
    }

    bool beginPrepared(const std::string &owner,
                       Draft draft)
    {
        if (m_draft.active() ||
            m_busy ||
            !draft.active() ||
            draft.size() == 0 ||
            draft.size() > ShortcutPresentation::maxEntries ||
            owner.empty() ||
            owner.front() != ':')
            return false;

        m_draft = std::move(draft);
        m_owner = owner;
        ++m_generation;

        return true;
    }

    bool validate(std::size_t index,
                  uint32_t keycode,
                  uint32_t modifiers,
                  Callback callback)
    {
        if (!m_draft.active() ||
            m_busy ||
            !callback ||
            !m_draft.entry(index))
            return false;

        m_busy = true;

        const auto generation = ++m_generation;

        const std::weak_ptr<bool> alive = m_alive;

        const bool queued = m_validator.validate(
            m_owner,
            keycode,
            modifiers,
            [this, alive, generation, index,
             callback = std::move(callback)](
                    std::optional<Result> result) mutable {
                if (alive.expired() ||
                    generation != m_generation ||
                    !m_busy)
                    return;

                m_busy = false;

                auto done = std::move(callback);

                if (!result) {
                    done(Status::Rejected);
                    return;
                }

                if (!m_draft.assign(index, std::move(*result))) {
                    done(Status::Conflict);
                    return;
                }

                done(Status::Assigned);
            });

        if (!queued) {
            m_busy = false;
            return false;
        }

        return true;
    }

    bool assignResolved(std::size_t index, Result result)
    {
        if (!m_draft.active() || m_busy)
            return false;

        return m_draft.assign(index, std::move(result));
    }

    void cancelValidation()
    {
        ++m_generation;
        m_busy = false;
        m_validator.cancel();
    }

    void cancel()
    {
        cancelValidation();
        m_draft.cancel();
        m_owner.clear();
    }

    bool active() const
    {
        return m_draft.active();
    }

    bool busy() const
    {
        return m_busy;
    }

    bool complete() const
    {
        return !m_busy && m_draft.complete();
    }

    std::optional<Batch> build() const
    {
        if (m_busy || !m_draft.active())
            return std::nullopt;

        return m_draft.build();
    }

    const Draft &draft() const
    {
        return m_draft;
    }

    const std::string &owner() const
    {
        return m_owner;
    }

private:
    Validator m_validator;
    Draft m_draft;

    std::string m_owner;

    uint64_t m_generation = 0;
    bool m_busy = false;

    std::shared_ptr<bool> m_alive =
            std::make_shared<bool>(true);
};
