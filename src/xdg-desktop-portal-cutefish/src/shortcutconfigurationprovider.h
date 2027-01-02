// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "shortcutconfigurationdraft.h"

#include <functional>
#include <optional>
#include <string>

class ShortcutConfigurationProvider
{
public:
    using Draft = ShortcutConfigurationDraft;
    using Batch = ShortcutApprovalBatch;

    using Completion =
        std::function<void(std::optional<Batch>)>;

    virtual ~ShortcutConfigurationProvider() = default;

    virtual bool show(
            const std::string &compositorOwner,
            const std::string &applicationId,
            Draft draft,
            Completion completion) = 0;

    virtual void cancel() = 0;
};
