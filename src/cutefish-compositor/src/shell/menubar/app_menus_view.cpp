// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/menubar/app_menus_view.h"

#include <optional>

#include "base/i18n.h"

#include <pwd.h>
#include <unistd.h>

#include "core/main_loop.h"
#include "cutefish/accounts/account_picture.h"
#include "cutefish/accounts/user_account.h"
#include "shell/shell.h"
#include "shell/menubar/bar_item.h"
#include "shell/menubar/menu_bar.h"
#include "shell/menubar/menu_row_fit.h"
#include "ui/image_view.h"
#include "ui/menu.h"
#include "ui/painter.h"
#include "ui/window.h"

using cutefish::i18n::tr;

namespace cutefish::shell {

class AppMenusView::Entry final : public BarItem
{
public:
    Entry(BarContext *bar, const AppMenusModel::Row &row)
        : BarItem(bar)
        , m_row(row)
    {
        if (row.kind == AppMenusModel::Kind::User) {
            setInsets(BarContext::kEdgeMargin - (BarContext::kItemGap - BarContext::kHighlightGap) / 2,
                      BarContext::kHighlightGap / 2);
            setGlyphWidth(BarContext::kIconSize);
            m_disc = addChild<Disc>();
            m_avatar = addChild<ui::ImageView>();
            m_avatar->setFillMode(ui::ImageView::FillMode::Stretch);
            m_avatar->setMipmap(true);
            m_avatar->setCornerRadius(BarContext::kIconSize / 2);
            m_avatar->setRendering(ui::ImageView::Rendering::MaskedLayer);
            m_avatar->onStatusChanged = [this](ui::ImageView::Status status) {
                m_disc->setVisible(status != ui::ImageView::Status::Ready);
            };
        } else {
            setInsets(BarContext::kHighlightGap / 2, BarContext::kHighlightGap / 2);
            m_label = addChild<BarLabel>();
            m_label->setText(row.title);
        }
        updateLook();
    }

    const AppMenusModel::Row &row() const { return m_row; }

    double preferredWidth() const
    {
        if (m_avatar)
            return BarContext::kItemGap / 2 + BarContext::kEdgeMargin + BarContext::kIconSize
                    + BarContext::kSmallSpacing * 2;
        return BarContext::kItemGap + m_label->sizeHint().width + BarContext::kSmallSpacing * 2;
    }

    void setAvatar(const std::string &file, ui::Color color)
    {
        if (!m_avatar)
            return;
        m_disc->setColor(color);
        m_avatar->setSource(file);
        m_disc->setVisible(m_avatar->status() != ui::ImageView::Status::Ready);
    }

    void updateLook()
    {
        if (m_label) {
            if (m_row.kind == AppMenusModel::Kind::Application)
                m_label->setWeight(600);
            m_label->setTextColor(bar()->menuTextColor());
            m_label->setDropShadow(bar()->lightContents());
        }
        barChanged();
    }

protected:
    void layout() override
    {
        if (m_avatar) {
            m_disc->setGeometry(centred({BarContext::kIconSize, BarContext::kIconSize}));
            m_avatar->setGeometry(centred({BarContext::kIconSize, BarContext::kIconSize}));
        }
        if (m_label)
            m_label->setGeometry(centred(m_label->sizeHint()));
    }

private:
    class Disc final : public ui::View
    {
    public:
        void setColor(ui::Color color)
        {
            if (color == m_color)
                return;
            m_color = color;
            requestPaint();
        }

    protected:
        void paint(ui::Painter &painter) override { painter.fillEllipse(localRect(), m_color); }

    private:
        ui::Color m_color;
    };

    const AppMenusModel::Row m_row;
    BarLabel *m_label = nullptr;
    Disc *m_disc = nullptr;
    ui::ImageView *m_avatar = nullptr;
};

AppMenusView::AppMenusView(Shell *shell, MenuBarAppMenusHost host)
    : m_host(std::move(host))
{
    setName("app-menus-view");
    setClipsChildren(true);
    m_overflow = addChild<Entry>(m_host.bar,
        AppMenusModel::Row{AppMenusModel::Kind::Menu, tr("More"), -1});
    m_overflow->setName("more-menus");
    m_overflow->setVisible(false);
    m_overflowMenu = std::make_unique<ui::Menu>();
    m_overflowMenu->setContinuousCorners(true);
    m_overflowMenu->setMinimumWidth(180);
    m_overflowMenu->onClosed = [this] { updateChecks(); };
    m_overflowMenu->onNavigateLeft = [this] {
        for (size_t i = m_visibleCount; i > 0; --i) {
            if (m_model->hasMenu(i - 1)) {
                open(int(i - 1), true);
                return;
            }
        }
    };
    m_overflowMenu->onNavigateRight = [this] {
        for (size_t i = 0; i < m_visibleCount; ++i) {
            if (m_model->hasMenu(i)) {
                open(int(i), true);
                return;
            }
        }
    };
    m_overflow->onClicked = [this](const ui::PointerEvent &event) {
        if (event.button != ui::MouseButton::Left)
            return;
        if (m_overflowMenu->isOpen())
            closeOverflow();
        else if (m_currentIndex >= 0 && size_t(m_currentIndex) >= m_visibleCount)
            close();
        else
            openOverflow();
    };
    m_overflow->onEntered = [this] {
        if (m_currentIndex >= 0 && size_t(m_currentIndex) < m_visibleCount)
            openOverflow();
    };
    MenuBar *menuBar = m_host.menuBar;
    m_model = std::make_unique<AppMenusModel>(shell, menuBar ? &menuBar->appMenuRegistrar() : nullptr,
                                              menuBar ? &menuBar->powerActions() : nullptr);

    m_subscriptions.push_back(m_model->switched.connect([this] {
        ++m_menuGeneration;
        endFlash();
        if (m_currentIndex > 0 || m_overflowMenu->isOpen())
            close();
    }));
    m_subscriptions.push_back(m_model->rowsChanged.connect([this] { rebuildEntries(); }));
    m_subscriptions.push_back(
            m_model->activationRequested.connect([this](size_t row) { open(int(row), true); }));
    m_subscriptions.push_back(m_model->menuClosed.connect([this] { onMenuClosed(); }));
    m_subscriptions.push_back(m_model->keyActivated.connect([this](size_t row) { flash(row); }));
    m_subscriptions.push_back(m_model->keyReleased.connect([this] { endFlash(); }));

    if (const passwd *entry = getpwuid(getuid()))
        m_userColor = ui::Color::rgb(accounts::pictureColor(entry->pw_name));
    setUserIcon({});
    if (shell->bus()) {
        if (base::dbus::Connection *system = base::dbus::Connection::system(core::mainLoop())) {
            m_account = std::make_unique<accounts::UserAccount>(system);
            m_subscriptions.push_back(m_account->changed.connect([this] { setUserIcon(m_account->iconFileName()); }));
            setUserIcon(m_account->iconFileName());
        }
    }
    rebuildEntries();
}

AppMenusView::~AppMenusView()
{
    m_subscriptions.clear();
    m_switching = true;
    m_overflowMenu->onClosed = nullptr;
    m_overflowMenu->close();
    if (m_openMenu)
        m_openMenu->close();
    m_openMenu = nullptr;
    m_model.reset();
}

BarItem *AppMenusView::entry(size_t index) const
{
    return index < m_entries.size() ? m_entries[index] : nullptr;
}

BarItem *AppMenusView::overflowEntry() const
{
    return m_overflow;
}

void AppMenusView::setUserIcon(const std::string &file)
{
    m_userIcon = file;
    if (!m_entries.empty())
        m_entries.front()->setAvatar(m_userIcon, m_userColor);
}

void AppMenusView::barChanged()
{
    for (Entry *entry : m_entries)
        entry->updateLook();
    m_overflow->updateLook();
    requestLayout();
}

void AppMenusView::rebuildEntries()
{
    ++m_menuGeneration;
    closeOverflow();
    const std::vector<AppMenusModel::Row> &rows = m_model->rows();

    size_t keep = 0;
    while (keep < m_entries.size() && keep < rows.size() && m_entries[keep]->row() == rows[keep]
           && rows[keep].kind == AppMenusModel::Kind::User)
        ++keep;
    while (m_entries.size() > keep) {
        Entry *entry = m_entries.back();
        m_entries.pop_back();
        std::shared_ptr<ui::View> retired(takeChild(entry));
        // Its own pointer handling may be what is running.
        core::mainLoop()->post([retired] {});
    }
    for (size_t i = keep; i < rows.size(); ++i) {
        Entry *entry = addChild<Entry>(m_host.bar, rows[i]);
        entry->setName(rows[i].kind == AppMenusModel::Kind::User ? "user" : "entry-" + rows[i].title);
        const int index = int(i);
        entry->onClicked = [this, index](const ui::PointerEvent &event) {
            if (event.button != ui::MouseButton::Left)
                return;
            if (m_currentIndex == index) {
                close();
            } else if (m_model->hasMenu(size_t(index))) {
                open(index);
            } else {
                close();
                m_model->trigger(size_t(index));
            }
        };
        entry->onEntered = [this, index] {
            if ((m_currentIndex != -1 && m_currentIndex != index) || m_overflowMenu->isOpen())
                open(index);
        };
        m_entries.push_back(entry);
    }
    if (!m_entries.empty())
        m_entries.front()->setAvatar(m_userIcon, m_userColor);

    if (m_currentIndex >= 0) {
        const std::optional<size_t> row =
                m_openMenu && m_openMenu->isOpen() ? m_model->rowOf(m_openMenu) : std::nullopt;
        if (row)
            m_currentIndex = int(*row);
        else
            close();
    }
    m_flashIndex = -1;
    updateChecks();
    requestLayout();
}

void AppMenusView::flash(size_t row)
{
    // A menu that is open holds the keyboard, so no key equivalent comes
    // from the application meanwhile.
    if (m_currentIndex != -1 || m_overflowMenu->isOpen() || row >= m_entries.size())
        return;
    endFlash();
    m_flashIndex = int(row);
    updateChecks();
}

void AppMenusView::endFlash()
{
    m_flashIndex = -1;
    updateChecks();
}

void AppMenusView::updateChecks()
{
    const int selected = m_currentIndex >= 0 ? m_currentIndex : m_flashIndex;
    for (size_t i = 0; i < m_entries.size(); ++i)
        m_entries[i]->setChecked(int(i) == selected && i < m_visibleCount);
    m_overflow->setChecked(m_overflowMenu->isOpen()
        || (selected >= 0 && size_t(selected) >= m_visibleCount && m_overflow->isVisible()));
}

void AppMenusView::layout()
{
    std::vector<double> widths;
    for (Entry *entry : m_entries)
        widths.push_back(entry->preferredWidth());
    const double moreWidth = m_overflow->preferredWidth();
    const MenuRowFit fit = fitMenuRows(widths, geometry().width, moreWidth);
    const bool overflowChanged = fit.overflow != m_overflow->isVisible() || fit.visible != m_visibleCount;
    if (overflowChanged) {
        closeOverflow();
        // A menu must never remain anchored to a title which has just moved
        // into or out of More.
        if (m_currentIndex >= 0
            && ((size_t(m_currentIndex) < m_visibleCount) != (size_t(m_currentIndex) < fit.visible)
                || (size_t(m_currentIndex) >= fit.visible && (!fit.overflow || fit.visible != m_visibleCount))))
            close();
    }
    m_visibleCount = fit.visible;
    double x = 0;
    const double height = geometry().height;
    for (size_t i = 0; i < m_entries.size(); ++i) {
        const bool visible = i < m_visibleCount;
        m_entries[i]->setVisible(visible);
        m_entries[i]->setGeometry(visible ? ui::RectF{x, 0, widths[i], height} : ui::RectF{});
        if (visible)
            x += widths[i];
    }
    m_overflow->setVisible(fit.overflow);
    m_overflow->setGeometry(fit.overflow ? ui::RectF{x, 0, moreWidth, height} : ui::RectF{});
    updateChecks();
}

void AppMenusView::openOverflow()
{
    if (!m_overflow->isVisible() || !window())
        return;
    close();
    if (m_host.closePanels)
        m_host.closePanels();
    if (m_host.closeTrayMenu)
        m_host.closeTrayMenu();
    m_overflowMenu->clear();
    const uint64_t generation = m_menuGeneration;
    for (size_t i = m_visibleCount; i < m_entries.size(); ++i) {
        const auto row = m_entries[i]->row();
        const auto title = row.kind == AppMenusModel::Kind::User ? tr("System Menu") : row.title;
        const size_t index = m_overflowMenu->addItem(title, [this, i, row, generation] {
            // Exported menus can change while More is open. Never dispatch
            // an old index to a replacement application or action.
            const auto &rows = m_model->rows();
            if (generation != m_menuGeneration || i >= rows.size() || rows[i] != row
                || !m_model->rowEnabled(i))
                return;
            if (m_model->hasMenu(i))
                open(int(i));
            else
                m_model->trigger(i);
        });
        m_overflowMenu->setItemMaximumWidth(index, 260);
        m_overflowMenu->setItemEnabled(index, m_model->rowEnabled(i));
    }
    m_overflowMenu->setAvailableGeometry(m_host.availableGeometry
        ? std::optional<ui::RectF>(m_host.availableGeometry()) : std::nullopt);
    m_overflowMenu->popupAt(window(), m_overflow->mapToWindow(
        {m_overflow->leftInset(), m_overflow->geometry().height + kPopupMargin}));
    updateChecks();
}

void AppMenusView::closeOverflow()
{
    if (m_overflowMenu->isOpen())
        m_overflowMenu->close();
    updateChecks();
}

void AppMenusView::open(int index, bool keyboard)
{
    if (index < 0 || size_t(index) >= m_entries.size())
        return;
    const bool hidden = size_t(index) >= m_visibleCount;
    if (hidden && !m_overflow->isVisible())
        return;
    Entry *entry = hidden ? m_overflow : m_entries[size_t(index)];
    ui::Window *window = this->window();
    if (!window)
        return;
    ui::Menu *menu = m_model->menuAt(size_t(index));
    if (!menu)
        return;

    closeOverflow();
    if (m_host.closePanels)
        m_host.closePanels();
    if (m_host.closeTrayMenu)
        m_host.closeTrayMenu();

    m_switching = true;
    if (m_openMenu && m_openMenu != menu)
        m_openMenu->close();
    m_switching = false;

    endFlash();
    m_currentIndex = index;
    m_openMenu = menu;
    updateChecks();

    const ui::PointF at = entry->mapToWindow({entry->leftInset(), entry->geometry().height + kPopupMargin});
    menu->setAvailableGeometry(m_host.availableGeometry ? std::optional<ui::RectF>(m_host.availableGeometry())
                                                        : std::nullopt);
    menu->onNavigateLeft = [this] { step(-1); };
    menu->onNavigateRight = [this] { step(1); };
    m_switching = true;
    menu->close();
    m_switching = false;
    // `keyboard` is ignored: no row is lit until a key or the pointer picks
    // one.
    (void)keyboard;
    menu->popupAt(window, at);
    if (!menu->isOpen())
        onMenuClosed();
}

void AppMenusView::close()
{
    ui::Menu *menu = m_openMenu;
    m_currentIndex = -1;
    m_openMenu = nullptr;
    m_flashIndex = -1;
    closeOverflow();
    updateChecks();
    if (menu) {
        m_switching = true;
        menu->close();
        m_switching = false;
    }
}

void AppMenusView::onMenuClosed()
{
    if (m_switching)
        return;
    if (m_openMenu && m_openMenu->isOpen())
        return;
    close();
}

void AppMenusView::step(int step)
{
    const int count = int(m_entries.size());
    for (int offset = 1; offset < count; ++offset) {
        const int index = ((m_currentIndex + step * offset) % count + count) % count;
        if (m_model->hasMenu(size_t(index))) {
            open(index, true);
            return;
        }
    }
}

} // namespace cutefish::shell
