// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "kdemenu.h"

#include <KApplicationTrader>
#include <KPluginMetaData>
#include <KServiceGroup>
#include <KSycoca>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIcon>

using namespace Qt::StringLiterals;

namespace ticktock::homesearch
{

QString appIdOf(const KService::Ptr &service)
{
    QString id = service->storageId();
    if (id.endsWith(".desktop"_L1)) {
        id.chop(8);
    }
    return id;
}

namespace
{
/// Whether the theme or the file has it.
bool hasIcon(const QString &icon)
{
    return QDir::isAbsolutePath(icon) ? QFile::exists(icon) : !QIcon::fromTheme(icon).isNull();
}

bool moduleInstalled(const QString &id)
{
    for (const auto *ns : {"plasma/kcms/systemsettings", "plasma/kcms/systemsettings_qwidgets"}) {
        if (KPluginMetaData::findPluginById(QString::fromLatin1(ns), id).isValid()) {
            return true;
        }
    }
    return false;
}
} // namespace

App appOf(const KService::Ptr &service)
{
    App app;
    app.id = appIdOf(service).toStdString();
    app.name = service->name().toStdString();
    // One that does not resolve is left out, for the generic one.
    const QString icon = service->icon();
    app.icon = hasIcon(icon) ? icon.toStdString() : std::string();
    app.genericName = service->genericName().toStdString();
    for (const QString &c : service->categories()) {
        app.categories.push_back(c.toStdString());
    }
    return app;
}

namespace
{
void collect(const KServiceGroup::Ptr &group, const std::string &folder, std::set<std::string> &seen, std::vector<App> &out)
{
    if (!group || !group->isValid()) {
        return;
    }
    // Sorted as the menu sorts (its Layout), without NoDisplay entries
    // (which covers OnlyShowIn, NotShowIn and kmenuedit's hidden ones).
    const KServiceGroup::List entries = group->entries(true, true, false, false);
    for (const KSycocaEntry::Ptr &entry : entries) {
        if (entry->isType(KST_KService)) {
            const KService::Ptr service(static_cast<KService *>(entry.data()));
            if (service->noDisplay() || !service->isApplication()) {
                continue;
            }
            App app = appOf(service);
            if (seen.insert(app.id).second) {
                app.menuFolder = folder;
                out.push_back(std::move(app));
            }
        } else if (entry->isType(KST_KServiceGroup)) {
            const KServiceGroup::Ptr sub(static_cast<KServiceGroup *>(entry.data()));
            if (sub->noDisplay()) {
                continue;
            }
            // The top-level folder's name: the first part of its path
            // ("Utilities/XUtilities/" files under "Utilities").
            std::string top = folder;
            if (top.empty()) {
                const QString rel = sub->relPath();
                top = rel.left(rel.indexOf(u'/')).toStdString();
            }
            collect(sub, top, seen, out);
        }
    }
}
} // namespace

std::vector<App> appsFromKdeMenu()
{
    std::vector<App> out;
    std::set<std::string> seen;
    collect(KServiceGroup::root(), std::string(), seen, out);
    return out;
}

InstalledApps::InstalledApps(std::set<std::string> modules)
    : m_modules(std::move(modules))
{
}

const InstalledApps::Found &InstalledApps::now()
{
    KSycoca::self()->ensureCacheValid();
    const QString database = KSycoca::absoluteFilePath();
    const Stamp stamp{database, QFileInfo(database).lastModified(), QIcon::themeName()};
    if (m_kept && stamp == m_stamp) {
        std::erase_if(m_withoutIcon, [this](const auto &missing) {
            if (!hasIcon(missing.second)) {
                return false;
            }
            m_found.apps[missing.first].icon = missing.second.toStdString();
            return true;
        });
        return m_found;
    }

    ++m_reads;
    m_found = {};
    m_found.apps = appsFromKdeMenu();
    m_found.fromMenu = !m_found.apps.empty();
    if (!m_found.fromMenu) {
        // No menu for this session's XDG_MENU_PREFIX, or an empty one: every
        // app KService knows rather than none.
        for (const KService::Ptr &s : KApplicationTrader::query([](const KService::Ptr &s) {
                 return !s->noDisplay();
             })) {
            m_found.apps.push_back(appOf(s));
        }
    }
    m_withoutIcon.clear();
    for (std::size_t i = 0; i < m_found.apps.size(); ++i) {
        if (!m_found.apps[i].icon.empty()) {
            continue;
        }
        if (const KService::Ptr service = KService::serviceByStorageId(QString::fromStdString(m_found.apps[i].id)); service && !service->icon().isEmpty()) {
            m_withoutIcon.emplace_back(i, service->icon());
        }
    }
    m_found.systemSettings = bool(KService::serviceByStorageId(u"systemsettings"_s));
    for (const std::string &module : m_modules) {
        if (moduleInstalled(QString::fromStdString(module))) {
            m_found.settingsModules.insert(module);
        }
    }
    m_stamp = stamp;
    // KService looks at the file at most every 1.5 s: a database written just
    // now may not be the one that was read. Then it is read again next time.
    m_kept = stamp.written.isValid() && stamp.written.msecsTo(QDateTime::currentDateTime()) > 2000;
    return m_found;
}

} // namespace ticktock::homesearch
