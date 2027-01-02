// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "core/common.h"

#include "base/signal.h"

#include <memory>
#include <map>
#include <string>
#include <vector>

namespace cutefish::base {
class Settings;
}

namespace fm {

// The browser's settings in ~/.config/cutefish/filemanager.conf, which this
// process alone writes; every window shares one instance.
class Preferences
{
public:
    enum ViewMethod {
        List = 0,
        Grid = 1,
        Columns = 2,
        Gallery = 3,
    };

    // Display options shared by ordinary folders unless pinned to a location.
    struct ViewOptions {
        int mode = Grid;
        double iconSize = 64;
        int columns = 7; // date, size, kind
        int sort = 0;
        bool descending = false;
        bool operator==(const ViewOptions&) const = default;
    };
    ViewOptions optionsFor(const std::string& url) const;
    bool hasFolderOptions(const std::string& url) const;
    void setFolderOptions(const std::string& url, ViewOptions options);
    void clearFolderOptions(const std::string& url);
    void setOptions(const std::string& url, ViewOptions options);
    void setViewFor(const std::string& url, int mode);
    void setSortFor(const std::string& url, int mode, bool descending);

    // Sidebar rows remain in the original PlacesModel; flags filter rendering.
    enum SidebarFlags { Internal = 1, Locations = 2, Network = 4, Trash = 8 };
    enum ToolbarFlags { NewFolder = 1, Info = 2, Terminal = 4, PreviewAction = 8, Connect = 16 };
    int sidebarSections() const { return m_sidebarSections; }
    void setSidebarSections(int flags);
    bool showSidebar() const { return m_showSidebar; }
    void setShowSidebar(bool show);
    int toolbarActions() const { return m_toolbarActions; }
    void setToolbarActions(int flags);
    bool showPreview() const { return m_showPreview; }
    void setShowPreview(bool show);
    bool foldersFirst() const { return m_foldersFirst; }
    void setFoldersFirst(bool first);
    bool searchHome() const { return m_searchHome; }
    void setSearchHome(bool home);
    std::string newWindowLocation() const { return m_newWindowLocation; }
    void setNewWindowLocation(std::string location);
    bool alternateOpenInTab() const { return m_alternateOpenInTab; }
    void setAlternateOpenInTab(bool value);
    bool showExtensions() const { return m_showExtensions; }
    void setShowExtensions(bool value);
    bool warnExtension() const { return m_warnExtension; }
    void setWarnExtension(bool value);
    bool showFreeSpace() const { return m_showFreeSpace; }
    void setShowFreeSpace(bool show);

    // Sort columns, the directory model's.
    enum SortColumn {
        Name = 0,
        Size = 1,
        ModifiedTime = 2,
        Type = 3,
        OriginalPath = 7,
        DeletionTime = 8,
    };

    static Preferences& instance();
    // For tests: another file.
    explicit Preferences(const std::string& path);
    ~Preferences();

    int viewMethod() const { return m_viewMethod; }
    void setViewMethod(int method);

    int sortMode() const { return m_sortMode; }
    bool sortDesc() const { return m_sortDesc; }
    void setSort(int mode, bool descending);
    int trashSortMode() const { return m_trashSortMode; }
    bool trashSortDesc() const { return m_trashSortDesc; }
    void setTrashSort(int mode, bool descending);

    double listOriginColumnWidth() const { return m_listOriginColumnWidth; }
    double listDateColumnWidth() const { return m_listDateColumnWidth; }
    double listSizeColumnWidth() const { return m_listSizeColumnWidth; }
    double listTypeColumnWidth() const { return m_listTypeColumnWidth; }
    void setListColumnWidths(double origin, double date, double size, double type);

    int maximumIconSize() const { return m_maximumIconSize; }
    int minimumIconSize() const { return m_minimumIconSize; }
    double gridIconSize() const { return m_gridIconSize; }
    void setGridIconSize(double size);

    // The width new windows open their sidebar at.
    double galleryRatio = .66;
    void saveGallery(double r) { galleryRatio = r; save(); }
    double sidebarWidth() const { return m_sidebarWidth; }
    void setSidebarWidth(double width);

    // In every folder, the desktop's included.
    bool showHiddenFiles() const { return m_showHiddenFiles; }
    void setShowHiddenFiles(bool show);

    // Optional browser footer rows, shared by all browser windows.
    bool showStatusBar() const { return m_showStatusBar; }
    void setShowStatusBar(bool show);
    bool showPathBar() const { return m_showPathBar; }
    void setShowPathBar(bool show);

    // [Network] recentServers, newest first, at most ten.
    std::vector<std::string> recentServers() const;
    void addRecentServer(const std::string& address);

    // [Launchers] trusted: launchers outside the application folders that the
    // user agreed to run, by the digest of their path and contents, newest first.
    bool trustsLauncher(const std::string& digest) const;
    void trustLauncher(const std::string& digest);

    // Any of the above changed.
    // Changes stay in memory, the file untouched (tools and tests).
    void setReadOnly(bool readOnly) { m_readOnly = readOnly; }

    base::Signal<> changed;

private:
    void save();

    std::unique_ptr<base::Settings> m_settings;
    bool m_readOnly = false;
    int m_viewMethod = Grid;
    int m_sortMode = Name;
    bool m_sortDesc = false;
    int m_trashSortMode = DeletionTime;
    bool m_trashSortDesc = true;
    double m_listOriginColumnWidth = 200;
    double m_listDateColumnWidth = 180;
    double m_listSizeColumnWidth = 96;
    double m_listTypeColumnWidth = 150;
    int m_maximumIconSize = 256;
    int m_minimumIconSize = 64;
    double m_gridIconSize = 64;
    double m_sidebarWidth = 190;
    bool m_showHiddenFiles = false;
    bool m_showStatusBar = false;
    bool m_showPathBar = false;
    int m_sidebarSections = 15;
    bool m_showSidebar = true;
    int m_toolbarActions = 0;
    bool m_showPreview = false;
    bool m_foldersFirst = true;
    bool m_searchHome = true;
    bool m_showFreeSpace = true;
    bool m_alternateOpenInTab = true;
    bool m_showExtensions = true;
    bool m_warnExtension = true;
    std::string m_newWindowLocation;
    int m_listColumns = 7;
    std::map<std::string, ViewOptions> m_folderOptions;

};

} // namespace fm
