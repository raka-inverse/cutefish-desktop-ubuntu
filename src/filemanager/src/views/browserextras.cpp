// SPDX-License-Identifier: BSD-3-Clause
#include "views/browserextras.h"
#include "core/thumbnails.h"
#include "model/foldermodel.h"
#include "base/i18n.h"
#include "ui/dialog_window.h"
#include "ui/icon.h"
#include "ui/image_view.h"
#include "ui/label.h"
#include "ui/painter.h"
#include "ui/color_provider.h"
#include "ui/theme.h"
#include <algorithm>

using cutefish::i18n::tr;

namespace fm {
FileSummary::FileSummary(FolderModel& model) : m_model(model)
{
    setName("fileSummary");
    setClipsChildren(true);
    m_name = addChild<ui::Label>();
    m_name->setWeight(600);
    m_name->setElide(ui::Label::Elide::Middle);
    m_name->setTextAlignment(ui::Label::TextAlignment::Center);
    m_details = addChild<ui::Label>();
    m_details->setElide(ui::Label::Elide::Right);
    m_details->setTextAlignment(ui::Label::TextAlignment::Center);
    m_image = addChild<ui::ImageView>();
    m_image->setFillMode(ui::ImageView::FillMode::PreserveAspectFit);
    m_icon = addChild<ui::ThemeIcon>("unknown", 72);
    m_previous = addChild<ui::DialogButton>("‹");
    m_next = addChild<ui::DialogButton>("›");
    m_previous->onClicked = [this] { browse(-1); };
    m_next->onClicked = [this] { browse(1); };
    for (int i = 0; i < 5; ++i) {
        Tile tile;
        tile.icon = addChild<ui::ThemeIcon>("unknown", 32);
        tile.image = addChild<ui::ImageView>();
        tile.image->setFillMode(ui::ImageView::FillMode::PreserveAspectFit);
        tile.image->setVisible(false);
        tile.text = addChild<ui::Label>();
        tile.text->setElide(ui::Label::Elide::Middle);
        tile.text->setTextAlignment(ui::Label::TextAlignment::Center);
        tile.button = addChild<ui::DialogButton>(" ");
        tile.button->onClicked = [this, i] {
            const int row = m_tiles[size_t(i)].row;
            if (row >= 0 && row < m_model.count()) {
                m_model.updateSelection({row}, false, false);
            }
        };
        // Button is below the tile; icons and labels are decorative.
        auto* icon=tile.icon; auto* text=tile.text; auto* image=tile.image;
        m_tiles.push_back(std::move(tile));
        raiseChild(icon);
        raiseChild(image);
        raiseChild(text);
    }
    setVisible(false);
}

void FileSummary::browse(int delta)
{
    if (!m_active || m_model.count() == 0) return;
    const auto rows = m_model.selectedRows();
    const int row = std::clamp(rows.empty() ? (delta < 0 ? m_model.count() - 1 : 0)
                                            : rows.front() + delta, 0, m_model.count() - 1);
    m_model.updateSelection({row}, false, false);
}

void FileSummary::refresh(bool active, bool gallery)
{
    m_active = active;
    m_gallery = gallery;
    setVisible(active);
    if (!active) {
        m_thumbnail = {};m_small = {};
        m_url.clear();
        m_image->setPixels(0,0,nullptr,0,true);
        for(auto& tile:m_tiles) {
            tile.thumbnail={}; tile.url.clear(); tile.image->setVisible(false);
            tile.image->setPixels(0,0,nullptr,0,true);
        }
        return;
    }
    const auto rows = m_model.selectedRows();
    const int row = rows.size() == 1 ? rows.front() : (gallery && rows.empty() && m_model.count() ? 0 : -1);
    const auto file = row >= 0 ? m_model.item(row) : FileItemPtr{};
    m_name->setText(file ? file->text() : tr("Select a file to preview"));
    m_details->setText(file ? m_model.fileTypeText(row) + "  •  " +
                           (file->isDir ? std::string() : formatSize(file->size) + "  •  ") +
                           m_model.modifiedDateText(row) : std::string());
    m_icon->setIconName(file ? file->iconName : "folder");
    const auto url = file ? file->url : std::string();
    const double opacity=m_model.cutMarked(url)?.5:1.;
    m_icon->setOpacity(opacity);
    m_image->setOpacity(opacity);
    const auto modified = file ? file->modified : 0;
    if (url != m_url || modified != m_modified) {
        m_url = url;
        m_modified = modified;
        m_thumbnail = {};m_small = {};
        m_image->setPixels(0,0,nullptr,0,true);
        m_image->setVisible(false);
        m_icon->setVisible(true);
        if (file && !file->isDir && file->isLocalFile() && !thumbnails::isOnMount(file->path)
            && thumbnails::canThumbnail(file->mimeType)) {
            // Join the gallery strip request, including a cold cache.
            m_small = thumbnails::load(file->path,modified,96,96,[this,url,modified](const ui::Bitmap& small){
                if(!m_active || m_url!=url || m_modified!=modified || m_image->isVisible() ||
                   small.isNull() || small.format()!=ui::Bitmap::Format::Argb32Premultiplied)return;
                m_image->setPixels(small.width(),small.height(),reinterpret_cast<const uint32_t*>(small.constBits()),small.stride(),true);
                m_image->setVisible(true);m_icon->setVisible(false);
            });
            m_thumbnail = thumbnails::load(file->path, modified, 768, 768, [this, url, modified](const ui::Bitmap& bitmap) {
                if (!m_active || m_url != url || m_modified != modified || bitmap.isNull()) return;
                if (bitmap.format() != ui::Bitmap::Format::Argb32Premultiplied) return;
                m_image->setPixels(bitmap.width(), bitmap.height(),
                                   reinterpret_cast<const uint32_t*>(bitmap.constBits()), bitmap.stride(), true);
                m_image->setVisible(true);
                m_icon->setVisible(false);
            });
        }
    }
    const int start = std::clamp(row - 2, 0, std::max(0, m_model.count() - int(m_tiles.size())));
    for (int i = 0; i < int(m_tiles.size()); ++i) {
        auto& tile = m_tiles[size_t(i)];
        tile.row = start + i < m_model.count() ? start + i : -1;
        const auto entry = tile.row >= 0 ? m_model.item(tile.row) : FileItemPtr{};
        const auto tileUrl=entry && gallery ? entry->url : std::string();
        const double alpha=m_model.cutMarked(tileUrl)?.5:1.;
        tile.icon->setOpacity(alpha);
        tile.image->setOpacity(alpha);
        const auto tileModified=entry ? entry->modified : 0;
        if (tileUrl!=tile.url || tileModified!=tile.modified) {
            tile.url=tileUrl; tile.modified=tileModified; tile.thumbnail={};
            tile.image->setPixels(0,0,nullptr,0,true);
            tile.image->setVisible(false);
            if (entry && gallery && !entry->isDir && entry->isLocalFile() &&
                !thumbnails::isOnMount(entry->path) && thumbnails::canThumbnail(entry->mimeType)) {
                tile.thumbnail=thumbnails::load(entry->path,tileModified,96,96,[this,i,tileUrl,tileModified](const ui::Bitmap& bitmap) {
                    auto& t=m_tiles[size_t(i)];
                    if (!m_active || !m_gallery || t.url!=tileUrl || t.modified!=tileModified ||
                        bitmap.isNull() || bitmap.format()!=ui::Bitmap::Format::Argb32Premultiplied) return;
                    t.image->setPixels(bitmap.width(),bitmap.height(),
                        reinterpret_cast<const uint32_t*>(bitmap.constBits()),bitmap.stride(),true);
                    t.image->setVisible(true);t.icon->setVisible(false);
                });
            }
        }
        tile.icon->setVisible(gallery && bool(entry) && !tile.image->isVisible());
        tile.text->setVisible(gallery && bool(entry));
        tile.button->setVisible(gallery && bool(entry));
        tile.button->setPrimary(tile.row >= 0 && tile.row == row);
        if (entry) {
            tile.icon->setIconName(entry->iconName);
            tile.text->setText(entry->text());
        }
    }
    m_previous->setVisible(gallery);
    m_next->setVisible(gallery);
    m_previous->setEnabled(row > 0);
    m_next->setEnabled(row >= 0 && row + 1 < m_model.count());
    requestLayout();
}

void FileSummary::layout()
{
    const auto rect = localRect();
    const double w = rect.width, h = rect.height;
    const double rail = m_gallery ? 80 : 0;
    const double imgH = std::max(0., h - 78 - rail);
    m_image->setGeometry({12, 10, std::max(0., w - 24), imgH});
    const double iconSize = std::min({72., imgH, std::max(0., w - 24)});
    m_icon->setGeometry({(w - iconSize)/2, 10 + (imgH-iconSize)/2, iconSize, iconSize});
    m_name->setGeometry({10, 12+imgH, std::max(0., w-20), 23});
    m_details->setGeometry({10, 36+imgH, std::max(0., w-20), 24});
    if (m_gallery) {
        const double y = std::max(0., h - rail);
        const double cell = std::clamp((w - 80) / double(m_tiles.size()), 0., 132.);
        const double startX = (w - cell * double(m_tiles.size())) / 2;
        m_previous->setGeometry({4, y+18, 30, 36});
        m_next->setGeometry({w-34, y+18, 30, 36});
        for (size_t i=0; i<m_tiles.size(); ++i) {
            auto& tile=m_tiles[i];
            const double x=startX+i*cell;
            tile.button->setGeometry({x+2, y+2, std::max(0., cell-4), 68});
            tile.icon->setGeometry({x+std::max(0., (cell-32)/2), y+7, std::min(32., cell), 32});
            tile.image->setGeometry({x+4,y+5,std::max(0.,cell-8),36});
            tile.text->setGeometry({x+4, y+43, std::max(0., cell-8), 20});
        }
    }
}
void FileSummary::paint(ui::Painter& painter)
{
    painter.fillRect(localRect(), ui::Theme::current().secondBackground);
    painter.fillRect({0,0,1,geometry().height}, ui::color(ui::ColorId::Separator));
}
}
