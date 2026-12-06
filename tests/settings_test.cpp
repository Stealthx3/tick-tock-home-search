// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// tick-tock-home's settings live in ticktockrc [Home] (the maintainer's
// decision 18 of 2026-12-01); an existing person's tick-tock-homerc moves
// there once, keeping their favorites and the taken-shortcuts record
// (src/host/homeapp/settingsmigration.h).

#include "crashguard.h"
#include "homesettings.h"
#include "settingsmigration.h"

#include <KConfig>
#include <KConfigGroup>
#include <KSharedConfig>

#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTest>

using namespace Qt::StringLiterals;

class SettingsTest : public QObject
{
    Q_OBJECT

    QString dir;
    QString path(const QString &name) const { return dir + u'/' + name; }
    KConfigGroup home() const
    {
        KSharedConfig::Ptr config = HomeSettings::self()->sharedConfig();
        config->reparseConfiguration();
        return config->group(u"Home"_s);
    }
    void writeOld(const QString &text) const
    {
        QFile f(path(u"tick-tock-homerc"_s));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(text.toUtf8());
    }

private Q_SLOTS:
    void initTestCase()
    {
        // Never the maintainer's own ticktockrc.
        QStandardPaths::setTestModeEnabled(true);
        dir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
        QDir().mkpath(dir);
    }
    void init()
    {
        QFile::remove(path(u"tick-tock-homerc"_s));
        QFile::remove(path(u"tick-tock-homerc.migrated"_s));
        QFile::remove(path(u"ticktockrc"_s));
        HomeSettings::self()->sharedConfig()->reparseConfiguration();
        HomeSettings::self()->load();
    }

    void freshStartHasThePlaceholderFavorites()
    {
        QVERIFY(!TickTockHome::migrateOldSettings());
        QVERIFY(HomeSettings::self()->findItem(u"FavoriteApps"_s)->isDefault());
        QCOMPARE(HomeSettings::self()->favoriteApps().value(0), u"org.kde.dolphin"_s);
        QCOMPARE(HomeSettings::self()->config()->name(), u"ticktockrc"_s);
    }

    void oldFileMovesOnce()
    {
        writeOld(uR"([Favorites]
Apps=org.kde.kate,org.kde.konsole

[TakenShortcuts][plasmashell | activate application launcher]
Action=plasmashell,activate application launcher
Removed=16777250
)"_s);
        QVERIFY(TickTockHome::migrateOldSettings());
        QVERIFY(!QFile::exists(path(u"tick-tock-homerc"_s)));
        QVERIFY(QFile::exists(path(u"tick-tock-homerc.migrated"_s)));

        QCOMPARE(HomeSettings::self()->favoriteApps(), (QStringList{u"org.kde.kate"_s, u"org.kde.konsole"_s}));
        QVERIFY(!HomeSettings::self()->findItem(u"FavoriteApps"_s)->isDefault());
        const KConfigGroup record = home().group(u"TakenShortcuts"_s).group(u"plasmashell | activate application launcher"_s);
        QCOMPARE(record.readEntry("Action", QStringList()), (QStringList{u"plasmashell"_s, u"activate application launcher"_s}));
        QCOMPARE(record.readEntry("Removed", QList<int>()), QList<int>{16777250});

        // Once: nothing left to move.
        QVERIFY(!TickTockHome::migrateOldSettings());
    }

    void emptyFavoritesStayEmpty()
    {
        writeOld(u"[Favorites]\nApps=\n"_s);
        QVERIFY(TickTockHome::migrateOldSettings());
        QVERIFY(HomeSettings::self()->favoriteApps().isEmpty());
        QVERIFY(!HomeSettings::self()->findItem(u"FavoriteApps"_s)->isDefault());
    }

    void ticktockrcWins()
    {
        {
            KConfig now(path(u"ticktockrc"_s), KConfig::SimpleConfig);
            KConfigGroup g = now.group(u"Home"_s);
            g.writeEntry("FavoriteApps", QStringList{u"firefox"_s});
            KConfigGroup r = g.group(u"TakenShortcuts"_s).group(u"kwin | Edit Tiles"_s);
            r.writeEntry("Action", QStringList{u"kwin"_s, u"Edit Tiles"_s});
            r.writeEntry("Removed", QList<int>{1});
            g = now.group(u"Pie"_s).group(u"Zoom"_s);
            g.writeEntry("home", 1.25);
        }
        HomeSettings::self()->sharedConfig()->reparseConfiguration();
        writeOld(uR"([Favorites]
Apps=org.kde.kate

[TakenShortcuts][kwin | Edit Tiles]
Action=kwin,Edit Tiles
Removed=2
)"_s);
        QVERIFY(TickTockHome::migrateOldSettings());
        QCOMPARE(HomeSettings::self()->favoriteApps(), QStringList{u"firefox"_s});
        const KConfigGroup record = home().group(u"TakenShortcuts"_s).group(u"kwin | Edit Tiles"_s);
        QCOMPARE(record.readEntry("Removed", QList<int>()), (QList<int>{1, 2}));
        // Other components' groups are left alone.
        QCOMPARE(HomeSettings::self()->sharedConfig()->group(u"Pie"_s).group(u"Zoom"_s).readEntry("home", 0.0), 1.25);
    }

    void crashGuardStopsALoop()
    {
        const QString file = QDir::tempPath() + u"/tt-crashguard-test/tick-tock/x.crashes"_s;
        QFile::remove(file);
        using TickTockHome::allowAutoRestart;
        QVERIFY(allowAutoRestart(file, 1000, false)); // a normal start is not a restart
        QVERIFY(allowAutoRestart(file, 1010, true)); // 1st restart
        QVERIFY(allowAutoRestart(file, 1020, true)); // 2nd
        QVERIFY(!allowAutoRestart(file, 1030, true)); // 3rd within 60 s: the next crash stays down
        QVERIFY(!allowAutoRestart(file, 1040, true));
        // The window moves on: a restart long after the loop is a normal one.
        QVERIFY(allowAutoRestart(file, 1200, true));
        QFile::remove(file);
    }
};

QTEST_GUILESS_MAIN(SettingsTest)
#include "settings_test.moc"
