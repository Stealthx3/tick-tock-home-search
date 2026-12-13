// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The Favorites ring follows Plasma's launcher favorites
// (src/host/homeapp/plasmafavorites.h): which apps from a fixture
// activity database (kactivitymanagerd's schema, its ResourceLink table),
// in which order from a fixture kactivitymanagerd-statsrc, and the desktop
// ids they are, in an isolated XDG tree.

#include "plasmafavorites.h"

#include <KConfig>
#include <KConfigGroup>
#include <KService>
#include <KSycoca>

#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#ifdef TICKTOCK_TEST_HAS_SQL
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#endif

using namespace Qt::StringLiterals;
using namespace ticktock::homesearch;

namespace
{
QTemporaryDir *dirs = nullptr;

void write(const QString &path, const QByteArray &text)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(text);
}

QByteArray app(const char *name, const char *extra = "")
{
    return QByteArray("[Desktop Entry]\nType=Application\nName=") + name + "\nExec=true\n" + extra;
}

// The default browser, the fixture's own: the test does not depend on
// mimeapps.list or on which browser the machine has.
KService::Ptr fixtureBrowser()
{
    return KService::serviceByStorageId(u"tt-browser.desktop"_s);
}

const QString Instance3 = u"org.kde.plasma.kickoff.favorites.instance-3"_s;
const QString Instance7 = u"org.kde.plasma.kicker.favorites.instance-7"_s;
const QString Activity = u"a1b2c3d4-0000-4000-8000-000000000001"_s;
} // namespace

class PlasmaFavoritesTest : public QObject
{
    Q_OBJECT

public:
    static void initMain()
    {
        // Before QCoreApplication: KService, KConfig and the activity
        // database read only this tree.
        dirs = new QTemporaryDir();
        const QString root = dirs->path();
        qputenv("XDG_DATA_HOME", (root + u"/data").toLocal8Bit());
        qputenv("XDG_DATA_DIRS", (root + u"/system").toLocal8Bit());
        qputenv("XDG_CONFIG_HOME", (root + u"/config").toLocal8Bit());
        qputenv("XDG_CONFIG_DIRS", (root + u"/xdg").toLocal8Bit());
        qputenv("XDG_CACHE_HOME", (root + u"/cache").toLocal8Bit());
        qputenv("XDG_CURRENT_DESKTOP", "KDE");
        // The test's own applications.menu, whatever the environment selects
        // (a Plasma session's plasma- prefix).
        qunsetenv("XDG_MENU_PREFIX");
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }

private Q_SLOTS:
    void initTestCase()
    {
        const QString apps = dirs->path() + u"/system/applications/"_s;
        write(apps + u"tt-term.desktop"_s, app("Term", "Actions=new;\n[Desktop Action new]\nName=New window\nExec=true\n"));
        write(apps + u"tt-editor.desktop"_s, app("Editor"));
        write(apps + u"tt-browser.desktop"_s, app("Browser", "MimeType=x-scheme-handler/http;x-scheme-handler/https;\n"));
        write(apps + u"tt-files.desktop"_s, app("Files"));
        // A menu that holds every app: KService 6.24 (Ubuntu 26.04's, for
        // Plasma 6.6 LTS) builds its app list through the XDG menu and,
        // without one, found none of these (pins round 27).
        write(dirs->path() + u"/xdg/menus/applications.menu"_s,
              "<Menu>\n <Name>Applications</Name>\n <DefaultAppDirs/>\n <DefaultDirectoryDirs/>\n <Include><All/></Include>\n</Menu>\n");
        KSycoca::self()->ensureCacheValid();
        QVERIFY2(KService::serviceByStorageId(u"tt-term.desktop"_s), "the fixture's apps are not in KService's database");
    }

    void cleanupTestCase()
    {
        delete dirs;
        dirs = nullptr;
    }

    void normalizes()
    {
        QCOMPARE(normalizedFavorite(u"org.kde.konsole.desktop"_s), u"applications:org.kde.konsole.desktop"_s);
        QCOMPARE(normalizedFavorite(u"applications:org.kde.konsole.desktop"_s), u"applications:org.kde.konsole.desktop"_s);
        QCOMPARE(normalizedFavorite(u"preferred://browser"_s), u"preferred://browser"_s);
        QCOMPARE(normalizedFavorite(u"/usr/share/applications/x.desktop"_s), u"/usr/share/applications/x.desktop"_s);
        QCOMPARE(favoriteResourceOf(u"org.kde.konsole"_s), u"applications:org.kde.konsole.desktop"_s);
    }

    void readsTheLaunchersOrders()
    {
        KConfig statsrc(dirs->path() + u"/orders-rc"_s, KConfig::SimpleConfig);
        statsrc.group(u"Favorites-"_s + Instance3 + u"-global"_s).writeEntry("ordering", QStringList{u"tt-editor.desktop"_s, u"preferred://browser"_s});
        statsrc.group(u"Favorites-"_s + Instance3 + u'-' + Activity).writeEntry("ordering", QStringList{u"applications:tt-term.desktop"_s});
        statsrc.group(u"Favorites-"_s + Instance7 + u"-another-activity"_s).writeEntry("ordering", QStringList{u"applications:tt-files.desktop"_s});
        statsrc.group(u"Favorites-org.ticktock.home-global"_s).writeEntry("ordering", QStringList{u"applications:tt-files.desktop"_s});
        statsrc.group(u"Favorites-some.other.client-global"_s).writeEntry("ordering", QStringList{u"applications:tt-files.desktop"_s});
        statsrc.group(u"General"_s).writeEntry("x", 1);

        const QList<FavoritesOrdering> orders = favoritesOrderings(statsrc, Activity);
        QCOMPARE(orders.size(), 2); // instance 3 and Tick-Tock's; not another activity's, not a client without an instance
        const auto kickoff = std::find_if(orders.cbegin(), orders.cend(), [](const FavoritesOrdering &o) {
            return o.client == Instance3;
        });
        QVERIFY(kickoff != orders.cend());
        QCOMPARE(kickoff->instance, 3);
        // The activity's order first, then the global one, normalized.
        QCOMPARE(kickoff->order,
                 (QStringList{u"applications:tt-term.desktop"_s, u"applications:tt-editor.desktop"_s, u"preferred://browser"_s}));
        const auto ours = std::find_if(orders.cbegin(), orders.cend(), [](const FavoritesOrdering &o) {
            return o.client == u"org.ticktock.home"_s;
        });
        QVERIFY(ours != orders.cend());
        QCOMPARE(ours->instance, -1);
    }

    void ordersAsTheLauncherHoldingMost()
    {
        const QList<FavoritesOrdering> orders{
            {Instance3, 3, {u"applications:tt-files.desktop"_s, u"applications:tt-term.desktop"_s}},
            {Instance7, 7, {u"preferred://browser"_s, u"applications:tt-editor.desktop"_s, u"applications:tt-term.desktop"_s}},
            {u"org.ticktock.home"_s, -1, {u"applications:tt-term.desktop"_s}},
        };
        const QStringList linked{u"applications:tt-term.desktop"_s, u"tt-editor.desktop"_s, u"preferred://browser"_s, u"applications:tt-zz.desktop"_s,
                                 u"applications:tt-aa.desktop"_s};
        QString client;
        // Instance 7 holds three of them: its order, then the rest by name.
        QCOMPARE(orderFavorites(linked, orders, &client),
                 (QStringList{u"preferred://browser"_s, u"applications:tt-editor.desktop"_s, u"applications:tt-term.desktop"_s,
                              u"applications:tt-aa.desktop"_s, u"applications:tt-zz.desktop"_s}));
        QCOMPARE(client, Instance7);

        // A tie: the highest instance.
        const QList<FavoritesOrdering> tie{
            {Instance7, 7, {u"applications:tt-term.desktop"_s, u"applications:tt-editor.desktop"_s}},
            {Instance3, 3, {u"applications:tt-editor.desktop"_s, u"applications:tt-term.desktop"_s}},
        };
        QCOMPARE(orderFavorites({u"applications:tt-editor.desktop"_s, u"applications:tt-term.desktop"_s}, tie, &client),
                 (QStringList{u"applications:tt-term.desktop"_s, u"applications:tt-editor.desktop"_s}));
        QCOMPARE(client, Instance7);

        // No saved order: by name.
        QCOMPARE(orderFavorites({u"applications:tt-term.desktop"_s, u"applications:tt-editor.desktop"_s}, {}, &client),
                 (QStringList{u"applications:tt-editor.desktop"_s, u"applications:tt-term.desktop"_s}));
        QVERIFY(client.isEmpty());
    }

    void mapsToInstalledApps()
    {
        // An action is its app; preferred://browser is the default http
        // handler; an app not installed and a document are left out; once each.
        QCOMPARE(favoriteAppIds({u"applications:tt-term.desktop?action=new"_s, u"preferred://browser"_s, u"applications:tt-gone.desktop"_s,
                                 u"file:///tmp/notes.txt"_s, u"tt-editor.desktop"_s, u"applications:tt-term.desktop"_s},
                                fixtureBrowser),
                 (QStringList{u"tt-term"_s, u"tt-browser"_s, u"tt-editor"_s}));
        // No default browser: preferred://browser is left out.
        QCOMPARE(favoriteAppIds({u"preferred://browser"_s, u"applications:tt-editor.desktop"_s}, [] {
                     return KService::Ptr();
                 }),
                 QStringList{u"tt-editor"_s});
    }

    void savesTheOrderAsTheLaunchersDo()
    {
        KConfig statsrc(dirs->path() + u"/save-rc"_s, KConfig::SimpleConfig);
        const QStringList order{u"applications:tt-editor.desktop"_s, u"applications:tt-files.desktop"_s};
        saveFavoritesOrder(statsrc, order, Activity, Instance3);
        for (const QString &group : QStringList{u"Favorites-"_s + Instance3 + u'-' + Activity, u"Favorites-"_s + Instance3 + u"-global"_s,
                                     u"Favorites-org.ticktock.home-"_s + Activity, u"Favorites-org.ticktock.home-global"_s}) {
            QCOMPARE(statsrc.group(group).readEntry("ordering", QStringList()), order);
        }
        // Read back: the same order, from the launcher's.
        QString client;
        QCOMPARE(orderFavorites({u"applications:tt-files.desktop"_s, u"applications:tt-editor.desktop"_s}, favoritesOrderings(statsrc, Activity), &client),
                 order);
        QCOMPARE(client, Instance3);
        // With no launcher order, only Tick-Tock's own is written.
        KConfig fresh(dirs->path() + u"/fresh-rc"_s, KConfig::SimpleConfig);
        saveFavoritesOrder(fresh, order, QString(), QString());
        QCOMPARE(fresh.groupList(), QStringList{u"Favorites-org.ticktock.home-global"_s});
    }

    void readsTheLinkedFavorites()
    {
        if (!plasmaFavoritesReadable()) {
            QSKIP("built without PlasmaActivitiesStats");
        }
#ifndef TICKTOCK_TEST_HAS_SQL
        QSKIP("built without Qt SQL for the fixture database");
#else
        // No database yet: none.
        QVERIFY(linkedFavoriteResources(Activity).isEmpty());

        // kactivitymanagerd's resources database, its schema (2015.02.09).
        const QString path = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/kactivitymanagerd/resources/database"_s;
        QDir().mkpath(QFileInfo(path).absolutePath());
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(u"QSQLITE"_s, u"fixture"_s);
            db.setDatabaseName(path);
            QVERIFY(db.open());
            QSqlQuery q(db);
            // As kactivitymanagerd keeps it: the library opens it read-only
            // and needs the write-ahead log already on.
            QVERIFY(q.exec(u"PRAGMA journal_mode = WAL"_s));
            for (const char *sql : {
                     "CREATE TABLE SchemaInfo (key text PRIMARY KEY, value text)",
                     "INSERT INTO SchemaInfo VALUES ('version', '2015.02.09')",
                     "CREATE TABLE ResourceEvent (usedActivity TEXT, initiatingAgent TEXT, targettedResource TEXT, start INTEGER, end INTEGER)",
                     "CREATE TABLE ResourceScoreCache (usedActivity TEXT, initiatingAgent TEXT, targettedResource TEXT, scoreType INTEGER, "
                     "cachedScore FLOAT, firstUpdate INTEGER, lastUpdate INTEGER, PRIMARY KEY(usedActivity, initiatingAgent, targettedResource))",
                     "CREATE TABLE ResourceLink (usedActivity TEXT, initiatingAgent TEXT, targettedResource TEXT, "
                     "PRIMARY KEY(usedActivity, initiatingAgent, targettedResource))",
                     "CREATE TABLE ResourceInfo (targettedResource TEXT, title TEXT, mimetype TEXT, autoTitle INTEGER, autoMimetype INTEGER, "
                     "PRIMARY KEY(targettedResource))",
                     // Global and this activity's favorites; another activity's,
                     // a favorite document and another agent's link are not.
                     "INSERT INTO ResourceLink VALUES (':global', 'org.kde.plasma.favorites.applications', 'applications:tt-term.desktop')",
                     "INSERT INTO ResourceLink VALUES (':global', 'org.kde.plasma.favorites.applications', 'preferred://browser')",
                     "INSERT INTO ResourceLink VALUES ('a1b2c3d4-0000-4000-8000-000000000001', 'org.kde.plasma.favorites.applications', "
                     "'applications:tt-editor.desktop')",
                     "INSERT INTO ResourceLink VALUES ('ffffffff-0000-4000-8000-000000000002', 'org.kde.plasma.favorites.applications', "
                     "'applications:tt-files.desktop')",
                     "INSERT INTO ResourceLink VALUES (':global', 'org.kde.plasma.favorites.documents', 'file:///tmp/notes.txt')",
                     "INSERT INTO ResourceLink VALUES (':global', 'org.kde.dolphin', 'applications:tt-files.desktop')",
                 }) {
                QVERIFY2(q.exec(QString::fromLatin1(sql)), qPrintable(q.lastError().text()));
            }
            db.close();
        }
        QSqlDatabase::removeDatabase(u"fixture"_s);

        QStringList linked = linkedFavoriteResources(Activity);
        linked.sort();
        QCOMPARE(linked, (QStringList{u"applications:tt-editor.desktop"_s, u"applications:tt-term.desktop"_s, u"preferred://browser"_s}));
        // With no current activity (kactivitymanagerd not running): the global ones.
        linked = linkedFavoriteResources(QString());
        linked.sort();
        QCOMPARE(linked, (QStringList{u"applications:tt-term.desktop"_s, u"preferred://browser"_s}));

        // The ring as the home pie builds it: Kickoff's order, desktop ids.
        KConfig statsrc(dirs->path() + u"/ring-rc"_s, KConfig::SimpleConfig);
        statsrc.group(u"Favorites-"_s + Instance3 + u"-global"_s)
            .writeEntry("ordering", QStringList{u"preferred://browser"_s, u"applications:tt-editor.desktop"_s, u"applications:tt-term.desktop"_s});
        QCOMPARE(favoriteAppIds(orderFavorites(linkedFavoriteResources(Activity), favoritesOrderings(statsrc, Activity)), fixtureBrowser),
                 (QStringList{u"tt-browser"_s, u"tt-editor"_s, u"tt-term"_s}));
#endif
    }
};

QTEST_GUILESS_MAIN(PlasmaFavoritesTest)
#include "plasmafavorites_test.moc"
