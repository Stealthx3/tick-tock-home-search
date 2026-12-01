// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "settingsmigration.h"

#include "homesettings.h"

#include <KConfig>
#include <KConfigGroup>
#include <KSharedConfig>

#include <QFile>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

bool TickTockHome::migrateOldSettings()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    const QString oldPath = dir + u"/tick-tock-homerc"_s;
    if (!QFile::exists(oldPath)) {
        return false;
    }
    const KConfig old(oldPath, KConfig::SimpleConfig);
    KSharedConfig::Ptr config = HomeSettings::self()->sharedConfig();
    KConfigGroup home = config->group(u"Home"_s);

    // Through the class, so a list equal to the default is not written
    // (KConfigXT's own behaviour; tick-tock-themes docs/settings-conventions.md).
    const KConfigGroup favorites = old.group(u"Favorites"_s);
    if (favorites.hasKey("Apps") && !home.hasKey("FavoriteApps")) {
        HomeSettings::self()->load();
        HomeSettings::self()->setFavoriteApps(favorites.readEntry("Apps", QStringList()));
        HomeSettings::self()->save();
    }

    const KConfigGroup taken = old.group(u"TakenShortcuts"_s);
    KConfigGroup record = home.group(u"TakenShortcuts"_s);
    for (const QString &name : taken.groupList()) {
        const KConfigGroup from = taken.group(name);
        KConfigGroup to = record.group(name);
        if (!to.exists()) {
            from.copyTo(&to);
            continue;
        }
        QList<int> removed = to.readEntry("Removed", QList<int>());
        for (int key : from.readEntry("Removed", QList<int>())) {
            if (!removed.contains(key)) {
                removed.append(key);
            }
        }
        to.writeEntry("Removed", removed);
        if (!to.hasKey("Action")) {
            to.writeEntry("Action", from.readEntry("Action", QStringList()));
        }
    }

    if (!config->sync()) {
        qWarning("tick-tock-home: could not write ticktockrc; tick-tock-homerc stays where it is");
        return false;
    }
    HomeSettings::self()->load();

    const QString done = oldPath + u".migrated"_s;
    QFile::remove(done);
    if (!QFile::rename(oldPath, done)) {
        qWarning("tick-tock-home: moved tick-tock-homerc into ticktockrc [Home], but could not rename it");
    } else {
        qInfo("tick-tock-home: moved tick-tock-homerc into ticktockrc [Home] (the old file is tick-tock-homerc.migrated)");
    }
    return true;
}
