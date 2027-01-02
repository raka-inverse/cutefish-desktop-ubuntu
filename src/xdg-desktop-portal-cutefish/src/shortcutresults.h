// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "shortcutapprovalbatch.h"
#include "shortcutrequestparser.h"

#include <cstddef>
#include <string>
#include <utility>

class ShortcutResults
{
public:
    using Variant = cutefish::base::dbus::Variant;
    using VariantMap = cutefish::base::dbus::VariantMap;

    using WireList = ShortcutRequestParser::WireList;

    static WireList shortcuts(
            const ShortcutApprovalBatch &batch)
    {
        WireList result;

        if (!batch.sealed())
            return result;

        result.reserve(batch.size());

        for (std::size_t i = 0; i < batch.size(); ++i) {
            const auto *item = batch.item(i);

            if (!item)
                return {};

            const auto &entry = item->entry;

            VariantMap properties{
                {"description", Variant(entry.description)},
                {"trigger_description", Variant(entry.keyLabel)}
            };

            result.emplace_back(
                    entry.id,
                    std::move(properties));
        }

        return result;
    }

    static VariantMap response(
            const ShortcutApprovalBatch &batch)
    {
        return {
            {"shortcuts",
             cutefish::base::dbus::Type<WireList>::toVariant(
                     shortcuts(batch))}
        };
    }
};
