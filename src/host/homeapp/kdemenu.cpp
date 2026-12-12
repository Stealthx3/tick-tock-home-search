// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "kdemenu.h"

#include <KServiceGroup>

#include <QDir>
#include <QFile>
#include <QIcon>

#include <set>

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

App appOf(const KService::Ptr &service)
{
    App app;
    app.id = appIdOf(service).toStdString();
    app.name = service->name().toStdString();
    // One that does not resolve is left out, for the generic one.
    const QString icon = service->icon();
    const bool resolves = QDir::isAbsolutePath(icon) ? QFile::exists(icon) : !QIcon::fromTheme(icon).isNull();
    app.icon = resolves ? icon.toStdString() : std::string();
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

} // namespace ticktock::homesearch
