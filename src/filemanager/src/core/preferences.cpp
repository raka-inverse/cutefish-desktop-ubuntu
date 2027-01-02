// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "core/preferences.h"
#include "core/config.h"

#include "base/paths.h"
#include "base/settings.h"

#include <algorithm>
#include <sstream>
#include <cmath>

namespace fm {

static constexpr size_t kMaxRecentServers = 10;
static constexpr size_t kMaxTrustedLaunchers = 200;

Preferences& Preferences::instance()
{
    static Preferences preferences(settingsFile());
    return preferences;
}

Preferences::Preferences(const std::string& path)
    : m_settings(std::make_unique<base::Settings>(path))
{
    base::Settings& s = *m_settings;
    m_viewMethod = int(s.intValue("viewMethod", m_viewMethod));
    m_sortMode = int(s.intValue("sortMode", m_sortMode));
    m_sortDesc = s.boolValue("sortDesc", m_sortDesc);
    m_trashSortMode = int(s.intValue("trashSortMode", m_trashSortMode));
    m_trashSortDesc = s.boolValue("trashSortDesc", m_trashSortDesc);
    m_listOriginColumnWidth = s.doubleValue("listOriginColumnWidth", m_listOriginColumnWidth);
    m_listDateColumnWidth = s.doubleValue("listDateColumnWidth", m_listDateColumnWidth);
    m_listSizeColumnWidth = s.doubleValue("listSizeColumnWidth", m_listSizeColumnWidth);
    m_listTypeColumnWidth = s.doubleValue("listTypeColumnWidth", m_listTypeColumnWidth);
    m_maximumIconSize = int(s.intValue("maximumIconSize", m_maximumIconSize));
    m_minimumIconSize = int(s.intValue("minimumIconSize", m_minimumIconSize));
    m_gridIconSize = s.doubleValue("gridIconSize", m_gridIconSize);
    galleryRatio = std::clamp(s.doubleValue("galleryRatio", .66), .25, .8);
    m_sidebarWidth = s.doubleValue("sidebarWidth", m_sidebarWidth);
    m_showHiddenFiles = s.boolValue("showHiddenFiles", m_showHiddenFiles);
    m_showStatusBar = s.boolValue("showStatusBar", m_showStatusBar);
    m_showPathBar = s.boolValue("showPathBar", m_showPathBar);
    m_viewMethod = std::clamp(m_viewMethod, int(List), int(Gallery));
    m_sidebarSections = int(s.intValue("sidebarSections", m_sidebarSections)) & 15;
    m_showSidebar = s.boolValue("showSidebar", m_showSidebar);
    m_toolbarActions = int(s.intValue("toolbarActions", m_toolbarActions)) & 31;
    m_showPreview = s.boolValue("showPreview", m_showPreview);
    m_foldersFirst = s.boolValue("foldersFirst", m_foldersFirst);
    m_searchHome = s.boolValue("searchHome", m_searchHome);
    m_showFreeSpace = s.boolValue("showFreeSpace", m_showFreeSpace);
    m_alternateOpenInTab = s.boolValue("alternateOpenInTab", m_alternateOpenInTab);
    m_showExtensions = s.boolValue("showExtensions", m_showExtensions);
    m_warnExtension = s.boolValue("warnExtension", m_warnExtension);
    m_newWindowLocation = s.stringValue("newWindowLocation", m_newWindowLocation);
    m_listColumns = int(s.intValue("listColumns", m_listColumns)) & 7;
    for (const auto& entry : s.stringListValue("folderViewOptions")) {
        const auto tab = entry.find('\t');
        if (tab == std::string::npos || tab + 1 == entry.size() || m_folderOptions.size() >= 128)
            continue;
        ViewOptions options;
        std::istringstream stream(entry.substr(0, tab));
        if (stream >> options.mode >> options.iconSize >> options.columns >> options.sort >> options.descending
            && options.mode >= List && options.mode <= Gallery && std::isfinite(options.iconSize)
            && options.iconSize >= 32 && options.iconSize <= 256 && options.sort >= Name && options.sort <= Type) {
            options.columns &= 7;
            m_folderOptions[entry.substr(tab + 1)] = options;
        }
    }
    // Type sorting used to be stored as 6, which is not a model column.
    if (m_sortMode == 6)
        m_sortMode = Type;
}

Preferences::~Preferences() = default;

void Preferences::save()
{
    if (m_readOnly) {
        changed.emit();
        return;
    }
    base::Settings& s = *m_settings;
    s.setValue("viewMethod", m_viewMethod);
    s.setValue("sortMode", m_sortMode);
    s.setValue("sortDesc", m_sortDesc);
    s.setValue("trashSortMode", m_trashSortMode);
    s.setValue("trashSortDesc", m_trashSortDesc);
    s.setValue("listOriginColumnWidth", m_listOriginColumnWidth);
    s.setValue("listDateColumnWidth", m_listDateColumnWidth);
    s.setValue("listSizeColumnWidth", m_listSizeColumnWidth);
    s.setValue("listTypeColumnWidth", m_listTypeColumnWidth);
    s.setValue("maximumIconSize", m_maximumIconSize);
    s.setValue("minimumIconSize", m_minimumIconSize);
    s.setValue("gridIconSize", m_gridIconSize);
    s.setValue("galleryRatio", galleryRatio);
    s.setValue("sidebarWidth", m_sidebarWidth);
    s.setValue("showHiddenFiles", m_showHiddenFiles);
    s.setValue("showStatusBar", m_showStatusBar);
    s.setValue("showPathBar", m_showPathBar);
    s.setValue("sidebarSections", m_sidebarSections);
    s.setValue("showSidebar", m_showSidebar);
    s.setValue("toolbarActions", m_toolbarActions);
    s.setValue("showPreview", m_showPreview);
    s.setValue("foldersFirst", m_foldersFirst);
    s.setValue("searchHome", m_searchHome);
    s.setValue("showFreeSpace", m_showFreeSpace);
    s.setValue("alternateOpenInTab", m_alternateOpenInTab);
    s.setValue("showExtensions", m_showExtensions);
    s.setValue("warnExtension", m_warnExtension);
    s.setValue("newWindowLocation", m_newWindowLocation);
    s.setValue("listColumns", m_listColumns);
    std::vector<std::string> entries;
    for (const auto& [url, o] : m_folderOptions) {
        std::ostringstream stream;
        stream << o.mode << ' ' << o.iconSize << ' ' << o.columns << ' ' << o.sort << ' ' << o.descending << '\t' << url;
        entries.push_back(stream.str());
    }
    s.setValue("folderViewOptions", entries);
    s.sync();
    changed.emit();
}

void Preferences::setShowHiddenFiles(bool show)
{
    if (m_showHiddenFiles == show)
        return;
    m_showHiddenFiles = show;
    save();
}

void Preferences::setShowStatusBar(bool show)
{
    if (m_showStatusBar == show)
        return;
    m_showStatusBar = show;
    save();
}

void Preferences::setShowPathBar(bool show)
{
    if (m_showPathBar == show)
        return;
    m_showPathBar = show;
    save();
}

void Preferences::setViewMethod(int method)
{
    if (method < List || method > Gallery || m_viewMethod == method)
        return;
    m_viewMethod = method;
    save();
}

Preferences::ViewOptions Preferences::optionsFor(const std::string& url) const
{
    if (const auto found = m_folderOptions.find(url); found != m_folderOptions.end())
        return found->second;
    return {m_viewMethod, m_gridIconSize, m_listColumns, m_sortMode >= Name && m_sortMode <= Type ? m_sortMode : Name, m_sortDesc};
}
bool Preferences::hasFolderOptions(const std::string& url) const { return m_folderOptions.contains(url); }
void Preferences::setFolderOptions(const std::string& url, ViewOptions o)
{
    if (!url.starts_with("/") || url.size() > 4096 || url.find('\t') != std::string::npos)
        return;
    o.mode = std::clamp(o.mode, int(List), int(Gallery));
    o.iconSize = std::isfinite(o.iconSize) ? std::clamp(o.iconSize, 32., 256.) : 64.;
    o.columns &= 7;
    o.sort = std::clamp(o.sort, int(Name), int(Type));
    if (hasFolderOptions(url) && optionsFor(url) == o)
        return;
    if (!hasFolderOptions(url) && m_folderOptions.size() >= 128)
        m_folderOptions.erase(m_folderOptions.begin());
    m_folderOptions[url] = o;
    save();
}
void Preferences::clearFolderOptions(const std::string& url)
{
    if (m_folderOptions.erase(url))
        save();
}
void Preferences::setOptions(const std::string& url, ViewOptions o)
{
    if (hasFolderOptions(url)) {
        setFolderOptions(url, o);
        return;
    }
    if (optionsFor({}) == o)
        return;
    m_viewMethod = std::clamp(o.mode, int(List), int(Gallery));
    m_gridIconSize = std::isfinite(o.iconSize) ? std::clamp(o.iconSize, 32., 256.) : 64.;
    m_listColumns = o.columns & 7;
    m_sortMode = std::clamp(o.sort, int(Name), int(Type));
    m_sortDesc = o.descending;
    save();
}
void Preferences::setViewFor(const std::string& url, int mode)
{
    auto o = optionsFor(url); o.mode = mode; setOptions(url, o);
}
void Preferences::setSortFor(const std::string& url, int mode, bool descending)
{
    auto o = optionsFor(url); o.sort = mode; o.descending = descending; setOptions(url, o);
}
void Preferences::setSidebarSections(int value)
{
    if (m_sidebarSections == (value & 15)) return;
    m_sidebarSections = value & 15;
    save();
}
void Preferences::setShowSidebar(bool value)
{
    if (m_showSidebar == (value)) return;
    m_showSidebar = value;
    save();
}
void Preferences::setToolbarActions(int value)
{
    if (m_toolbarActions == (value & 31)) return;
    m_toolbarActions = value & 31;
    save();
}
void Preferences::setShowPreview(bool value)
{
    if (m_showPreview == (value)) return;
    m_showPreview = value;
    save();
}
void Preferences::setFoldersFirst(bool value)
{
    if (m_foldersFirst == (value)) return;
    m_foldersFirst = value;
    save();
}
void Preferences::setSearchHome(bool value)
{
    if (m_searchHome == (value)) return;
    m_searchHome = value;
    save();
}
void Preferences::setAlternateOpenInTab(bool value)
{
    if (m_alternateOpenInTab == value) return;
    m_alternateOpenInTab=value; save();
}
void Preferences::setShowExtensions(bool value)
{
    if (m_showExtensions == value) return;
    m_showExtensions=value; save();
}
void Preferences::setWarnExtension(bool value)
{
    if (m_warnExtension == value) return;
    m_warnExtension=value; save();
}
void Preferences::setShowFreeSpace(bool value)
{
    if (m_showFreeSpace == (value)) return;
    m_showFreeSpace = value;
    save();
}
void Preferences::setNewWindowLocation(std::string value)
{
    if (m_newWindowLocation == (value)) return;
    m_newWindowLocation = value;
    save();
}

void Preferences::setSort(int mode, bool descending)
{
    if (m_sortMode == mode && m_sortDesc == descending)
        return;
    m_sortMode = mode;
    m_sortDesc = descending;
    save();
}

void Preferences::setTrashSort(int mode, bool descending)
{
    if (m_trashSortMode == mode && m_trashSortDesc == descending)
        return;
    m_trashSortMode = mode;
    m_trashSortDesc = descending;
    save();
}

void Preferences::setListColumnWidths(double origin, double date, double size, double type)
{
    if (m_listOriginColumnWidth == origin && m_listDateColumnWidth == date && m_listSizeColumnWidth == size
        && m_listTypeColumnWidth == type)
        return;
    m_listOriginColumnWidth = origin;
    m_listDateColumnWidth = date;
    m_listSizeColumnWidth = size;
    m_listTypeColumnWidth = type;
    save();
}

void Preferences::setGridIconSize(double size)
{
    if (m_gridIconSize == size)
        return;
    m_gridIconSize = size;
    save();
}

void Preferences::setSidebarWidth(double width)
{
    if (m_sidebarWidth == width)
        return;
    m_sidebarWidth = width;
    save();
}

std::vector<std::string> Preferences::recentServers() const
{
    m_settings->reload();
    return m_settings->stringListValue("Network/recentServers");
}

void Preferences::addRecentServer(const std::string& address)
{
    std::vector<std::string> servers = recentServers();
    std::erase(servers, address);
    servers.insert(servers.begin(), address);
    if (servers.size() > kMaxRecentServers)
        servers.resize(kMaxRecentServers);
    m_settings->setValue("Network/recentServers", servers);
    m_settings->sync();
}

bool Preferences::trustsLauncher(const std::string& digest) const
{
    m_settings->reload();
    const std::vector<std::string> trusted = m_settings->stringListValue("Launchers/trusted");
    return std::find(trusted.begin(), trusted.end(), digest) != trusted.end();
}

void Preferences::trustLauncher(const std::string& digest)
{
    m_settings->reload();
    std::vector<std::string> trusted = m_settings->stringListValue("Launchers/trusted");
    std::erase(trusted, digest);
    trusted.insert(trusted.begin(), digest);
    if (trusted.size() > kMaxTrustedLaunchers)
        trusted.resize(kMaxTrustedLaunchers);
    m_settings->setValue("Launchers/trusted", trusted);
    m_settings->sync();
}

} // namespace fm
