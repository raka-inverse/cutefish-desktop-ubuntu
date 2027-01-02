// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "views/viewmodebuttons.h"
#include "core/preferences.h"

#include "base/i18n.h"
#include "ui/header_button.h"
#include "ui/header_button_group.h"
#include "ui/painter.h"
#include "ui/path.h"
#include "ui/theme.h"
#include "ui/window.h"
#include "ui/window_controls.h"

#include <algorithm>
#include <cmath>

namespace fm {

using cutefish::i18n::tr;

static constexpr double kHeight = ui::HeaderButtonGroup::kSegment;
static constexpr double kInset = 3;
static constexpr double kItemWidth = 28;
static constexpr double kGap = 4;
static constexpr double kEndPadding = kInset - kGap / 2;

class ViewModeButton : public ui::HeaderButton
{
public:
    explicit ViewModeButton(Preferences::ViewMethod mode)
        : ui::HeaderButton({}, kHeight)
        , m_mode(mode)
    {
        setTracksHover(true);
        if (mode == Preferences::List) {
            for (double y : {-4.0, 0.0, 4.0}) {
                m_dots.addEllipse({-6, y - 0.8, 1.6, 1.6});
                m_outline.moveTo(-2.5, y);
                m_outline.lineTo(5.5, y);
            }
        } else if (mode == Preferences::Columns) {
            for (double x : {-6.,-2.,2.}) {
                m_outline.moveTo(x,-5); m_outline.lineTo(x,5);
                m_outline.lineTo(x+3,5); m_outline.lineTo(x+3,-5);m_outline.lineTo(x,-5);
            }
        } else if (mode == Preferences::Gallery) {
            m_outline.moveTo(-6,-5);m_outline.lineTo(6,-5);m_outline.lineTo(6,2);
            m_outline.lineTo(-6,2);m_outline.lineTo(-6,-5);
            for(double x:{-6.,-2.,2.}) {m_outline.moveTo(x,5);m_outline.lineTo(x+3,5);}
        }
    }

protected:
    void paint(ui::Painter& painter) override
    {
        const ui::RectF plate = localRect().shrunk({kGap / 2, kInset, kGap / 2, kInset});
        painter.save();
        painter.clipRoundedRect(plate, plate.height / 2);
        paintSegment(painter);
        const bool dark = window() ? window()->headerDarkMode() : ui::Theme::current().darkMode;
        const bool active = window() && window()->isActive();
        const ui::Color ink = ui::window_controls::inkColor(dark, active || isHovered());
        const ui::Rect bounds = painter.snappedRect(plate);
        painter.multiplyOpacity(isEnabled() ? 0.76 : 0.27);
        if (m_mode == Preferences::Grid) {
            paintGrid(painter, bounds, ink);
        } else {
            painter.translate({(bounds.x + bounds.width / 2.0) / painter.scale() - painter.offset().x,
                               (bounds.y + bounds.height / 2.0) / painter.scale() - painter.offset().y});
            painter.strokePath(m_outline, ink, 0.9);
            painter.fillPath(m_dots, ink);
        }
        painter.restore();
    }

private:
    static void paintGrid(ui::Painter& painter, ui::Rect bounds, ui::Color ink)
    {
        const double scale = painter.scale();
        const int size = int(std::round(12 * scale));
        const int tile = int(std::round(5 * scale));
        const int left = bounds.x + (bounds.width - size) / 2;
        const int top = bounds.y + (bounds.height - size) / 2;
        const int stroke = painter.borderWidth(0.9);
        // Keep the same ink coverage when the border rounds up to whole device pixels.
        painter.multiplyOpacity(std::min(1.0, 0.9 * scale / stroke));
        for (int y : {top, top + size - tile}) {
            for (int x : {left, left + size - tile}) {
                const ui::RectF box {x / scale - painter.offset().x, y / scale - painter.offset().y,
                                     tile / scale, tile / scale};
                painter.strokeRoundedRect(box, 1.5, ink, stroke, ui::Corners::Circular);
            }
        }
    }

    Preferences::ViewMethod m_mode;
    ui::Path m_outline;
    ui::Path m_dots;
};

ViewModeButtons::ViewModeButtons()
{
    setMovesWindow(true);
    m_icons = addChild<ViewModeButton>(Preferences::Grid);
    m_icons->setName("iconsButton");
    m_list = addChild<ViewModeButton>(Preferences::List);
    m_list->setName("listButton");
    m_columns = addChild<ViewModeButton>(Preferences::Columns);
    m_columns->setName("columnButton");
    m_gallery = addChild<ViewModeButton>(Preferences::Gallery);
    m_gallery->setName("galleryButton");
    auto choose = [this](int mode) {
        if (onModeSelected) onModeSelected(mode);
        else Preferences::instance().setViewMethod(mode);
    };
    m_icons->onClicked = [choose] { choose(Preferences::Grid); };
    m_list->onClicked = [choose] { choose(Preferences::List); };
    m_columns->onClicked = [choose] { choose(Preferences::Columns); };
    m_gallery->onClicked = [choose] { choose(Preferences::Gallery); };
    retranslate();
}

void ViewModeButtons::retranslate()
{
    m_icons->setToolTip(tr("as Icons"));
    m_list->setToolTip(tr("as List"));
    m_columns->setToolTip(tr("as Columns"));
    m_gallery->setToolTip(tr("as Gallery"));
}

void ViewModeButtons::updateMode(bool arranged, int mode)
{
    m_icons->setChecked(arranged || mode == Preferences::Grid);
    m_list->setChecked(!arranged && mode == Preferences::List);
    m_columns->setChecked(!arranged && mode == Preferences::Columns);
    m_gallery->setChecked(!arranged && mode == Preferences::Gallery);
    m_list->setEnabled(!arranged);
    m_columns->setEnabled(!arranged);
    m_gallery->setEnabled(!arranged);
}

ui::SizeF ViewModeButtons::sizeHint() const
{
    return {4 * kItemWidth + 2 * kEndPadding, kHeight};
}

ui::RectF ViewModeButtons::visualRect() const
{
    return ui::window_controls::visualRect(localRect(), {});
}

void ViewModeButtons::layout()
{
    m_icons->setGeometry({kEndPadding, 0, kItemWidth, kHeight});
    m_list->setGeometry({kEndPadding + kItemWidth, 0, kItemWidth, kHeight});
    m_columns->setGeometry({kEndPadding + 2*kItemWidth, 0, kItemWidth, kHeight});
    m_gallery->setGeometry({kEndPadding + 3*kItemWidth, 0, kItemWidth, kHeight});
}

void ViewModeButtons::paint(ui::Painter& painter)
{
    const bool dark = window() ? window()->headerDarkMode() : ui::Theme::current().darkMode;
    ui::window_controls::paintGroupPlate(painter, localRect(), dark);
}

} // namespace fm
