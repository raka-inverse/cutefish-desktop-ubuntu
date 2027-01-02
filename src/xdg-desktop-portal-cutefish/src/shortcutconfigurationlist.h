// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "shortcutconfigurationdraft.h"

#include "ui/dialog_window.h"
#include "ui/label.h"
#include "ui/layout.h"
#include "ui/scroll_view.h"
#include "ui/view.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <string>
#include <utility>
#include <vector>

class ShortcutConfigurationList final
    : public cutefish::ui::ScrollView
{
public:
    using Draft = ShortcutConfigurationDraft;
    using Label = cutefish::ui::Label;
    using Button = cutefish::ui::DialogButton;
    using Column = cutefish::ui::Column;
    using Row = cutefish::ui::Row;

    struct Text {
        std::string record;
        std::string change;
        std::string unassigned;
    };

    ShortcutConfigurationList()
    {
        setScrollDirections(false, true);
        setElastic(true);
        setCornerRadius(12);

        setVerticalBarPolicy(
            ScrollView::BarPolicy::AsNeeded);
    }

    static double preferredHeight(std::size_t count)
    {
        const auto rows =
            std::min<std::size_t>(count, 4);

        return static_cast<double>(rows) * 60.0;
    }

    cutefish::ui::SizeF sizeHint() const override
    {
        return {440, preferredHeight(m_rows.size())};
    }

    double heightForWidth(double) const override
    {
        return preferredHeight(m_rows.size());
    }

    bool initialize(const Draft &draft, Text text)
    {
        if (m_initialized ||
            !draft.active() ||
            draft.size() == 0 ||
            draft.size() > ShortcutPresentation::maxEntries)
            return false;

        if (text.record.empty() ||
            text.change.empty() ||
            text.unassigned.empty())
            return false;

        for (std::size_t i = 0; i < draft.size(); ++i) {
            if (!draft.entry(i))
                return false;
        }

        m_text = std::move(text);

        auto *list = setContent<Column>();

        list->setSpacing(16);

        cutefish::ui::LayoutHints fullWidth{};
        fullWidth.fillWidth = true;

        m_rows.reserve(draft.size());

        for (std::size_t i = 0; i < draft.size(); ++i) {
            const auto *entry = draft.entry(i);

            auto *row = list->addChild<Row>();

            row->setSpacing(12);
            row->setLayoutHints(fullWidth);

            auto *details = row->addChild<Column>();

            details->setSpacing(4);
            details->setLayoutHints(fullWidth);

            auto *title = details->addChild<Label>(
                entry->description);

            title->setFontSize(15);
            title->setWrap(true);
            title->setLayoutHints(fullWidth);

            auto *value = details->addChild<Label>();

            value->setFontSize(13);
            value->setWrap(true);
            value->setLayoutHints(fullWidth);

            auto *button = row->addChild<Button>(
                m_text.record);

            button->onClicked = [this, i] {
                if (m_recording || i >= m_rows.size())
                    return;

                auto callback = onRecord;

                if (callback)
                    callback(i);
            };

            m_rows.push_back({
                entry->id,
                value,
                button
            });
        }

        m_initialized = true;

        return refresh(draft, false);
    }

    bool refresh(const Draft &draft, bool recording)
    {
        if (!m_initialized ||
            !draft.active() ||
            draft.size() != m_rows.size())
            return false;

        for (std::size_t i = 0; i < m_rows.size(); ++i) {
            const auto *entry = draft.entry(i);

            if (!entry || entry->id != m_rows[i].id)
                return false;
        }

        m_recording = recording;

        for (std::size_t i = 0; i < m_rows.size(); ++i) {
            const auto *assignment = draft.assignment(i);

            auto &row = m_rows[i];

            row.value->setText(
                assignment
                    ? assignment->label
                    : m_text.unassigned);

            row.button->setText(
                assignment
                    ? m_text.change
                    : m_text.record);

            row.button->setEnabled(!recording);
        }

        requestLayout();

        return true;
    }

    std::size_t count() const
    {
        return m_rows.size();
    }

    bool initialized() const
    {
        return m_initialized;
    }

    bool recording() const
    {
        return m_recording;
    }

    std::function<void(std::size_t)> onRecord;

private:
    struct Item {
        std::string id;
        Label *value;
        Button *button;
    };

    std::vector<Item> m_rows;
    Text m_text;

    bool m_initialized = false;
    bool m_recording = false;
};
