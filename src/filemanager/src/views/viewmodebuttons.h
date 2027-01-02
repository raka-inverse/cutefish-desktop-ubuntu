// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "core/common.h"

#include "ui/view.h"
#include <functional>

namespace cutefish::ui {
class HeaderButton;
}

namespace fm {

class ViewModeButtons : public ui::View
{
public:
    ViewModeButtons();

    void retranslate();
    void updateMode(bool arranged, int mode);
    std::function<void(int)> onModeSelected;
    ui::SizeF sizeHint() const override;
    ui::RectF visualRect() const override;

protected:
    void layout() override;
    void paint(ui::Painter& painter) override;

private:
    ui::HeaderButton* m_icons;
    ui::HeaderButton* m_list;
    ui::HeaderButton* m_columns;
    ui::HeaderButton* m_gallery;
};

} // namespace fm
