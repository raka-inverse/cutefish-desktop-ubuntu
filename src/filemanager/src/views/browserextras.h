// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include "core/common.h"
#include "core/fileitem.h"
#include "base/signal.h"
#include "ui/view.h"
#include <vector>
#include <string>

namespace cutefish::ui { class Label; class ImageView; class ThemeIcon; class DialogButton; }
namespace fm {
class FolderModel;

// Preview uses the existing bounded thumbnail
// cache. The gallery rail loads at most five small nearby thumbnails.
class FileSummary : public ui::View
{
public:
    explicit FileSummary(FolderModel& model);
    void refresh(bool active, bool gallery);
    void setActive(bool active, bool gallery) { if (m_active != active || m_gallery != gallery) refresh(active, gallery); }
    void browse(int delta);
protected:
    void layout() override;
    void paint(ui::Painter& painter) override;
private:
    struct Tile {
        ui::ThemeIcon* icon;
        ui::Label* text;
        ui::ImageView* image;
        ui::DialogButton* button;
        int row = -1;
        std::string url;
        int64_t modified = 0;
        base::Subscription thumbnail;
    };
    FolderModel& m_model;
    ui::Label* m_name;
    ui::Label* m_details;
    ui::ImageView* m_image;
    ui::ThemeIcon* m_icon;
    ui::DialogButton* m_previous;
    ui::DialogButton* m_next;
    std::vector<Tile> m_tiles;
    base::Subscription m_thumbnail,m_small;
    std::string m_url;
    int64_t m_modified = 0;
    bool m_gallery = false;
    bool m_active = false;
};
}
