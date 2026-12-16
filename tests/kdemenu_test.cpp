// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Apps follows KDE's application menu, as Plasma's launcher does
// (src/host/homeapp/kdemenu.h): an isolated XDG tree with its own
// applications.menu, a kmenuedit merge file and desktop files. What the menu
// files is in Apps, in the ring of its menu folder; what it leaves out, what
// kmenuedit hides or excludes and what is only for another desktop is not.

#include "kdemenu.h"

#include <homemenu.h>

#include <KSycoca>

#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>
#include <map>

using namespace Qt::StringLiterals;
using namespace ticktock::homesearch;
using ticktock::pieengine::MenuItem;

namespace
{
QTemporaryDir *systemDirs = nullptr;

void write(const QString &path, const QByteArray &text)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(text);
}

QByteArray app(const char *name, const char *categories, const char *extra = "")
{
    return QByteArray("[Desktop Entry]\nType=Application\nName=") + name + "\nExec=true\nIcon=application-x-executable\nCategories=" + categories
        + "\n" + extra;
}

const MenuItem *child(const MenuItem &item, const std::string &id)
{
    for (const MenuItem &c : item.items) {
        if (c.id == id) {
            return &c;
        }
    }
    return nullptr;
}

std::vector<std::string> ids(const MenuItem *ring)
{
    std::vector<std::string> out;
    if (ring) {
        for (const MenuItem &c : ring->items) {
            out.push_back(c.id);
        }
    }
    return out;
}
} // namespace

class KdeMenuTest : public QObject
{
    Q_OBJECT

public:
    // Before the application exists: KService reads these once.
    static void initMain()
    {
        QStandardPaths::setTestModeEnabled(true); // ~/.qttest, never the person's own files
        systemDirs = new QTemporaryDir;
        qputenv("XDG_DATA_DIRS", (systemDirs->path() + u"/share"_s).toUtf8());
        qputenv("XDG_CONFIG_DIRS", (systemDirs->path() + u"/xdg"_s).toUtf8());
        qputenv("XDG_MENU_PREFIX", "tttest-");
        qputenv("XDG_CURRENT_DESKTOP", "KDE");
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }

private:
    QString localApps() const
    {
        return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/applications"_s;
    }
    QString localMenus() const
    {
        return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/menus"_s;
    }

private Q_SLOTS:
    void initTestCase()
    {
        const QString share = systemDirs->path() + u"/share"_s;
        // The system's menu, as Plasma's: folders by category, one app filed
        // by name, one at the top, kmenuedit's file merged last.
        write(systemDirs->path() + u"/xdg/menus/tttest-applications.menu"_s, R"(<?xml version="1.0"?>
<Menu>
  <Name>Applications</Name>
  <DefaultAppDirs/>
  <DefaultDirectoryDirs/>
  <Include><Filename>tt-top.desktop</Filename></Include>
  <Menu>
    <Name>Internet</Name>
    <Directory>tt-internet.directory</Directory>
    <Include><Category>Network</Category></Include>
  </Menu>
  <Menu>
    <Name>Utilities</Name>
    <Directory>tt-utilities.directory</Directory>
    <Include><Category>Utility</Category></Include>
  </Menu>
  <Menu>
    <Name>Games</Name>
    <Directory>tt-games.directory</Directory>
    <Include><Filename>tt-oddball.desktop</Filename></Include>
  </Menu>
  <MergeFile>applications-kmenuedit.menu</MergeFile>
</Menu>
)");
        for (const char *d : {"internet", "utilities", "games"}) {
            write(share + u"/desktop-directories/tt-%1.directory"_s.arg(QLatin1StringView(d)),
                  QByteArray("[Desktop Entry]\nType=Directory\nName=") + d + "\n");
        }
        write(share + u"/applications/tt-browser.desktop"_s, app("Browser", "Network;"));
        write(share + u"/applications/tt-editor.desktop"_s, app("Editor", "Utility;"));
        // Office by its categories, but the menu files it under Games.
        write(share + u"/applications/tt-oddball.desktop"_s, app("Oddball", "Office;"));
        // At the menu's top: its ring by its categories.
        write(share + u"/applications/tt-top.desktop"_s, app("Top", "Game;"));
        // In no folder of this menu.
        write(share + u"/applications/tt-unfiled.desktop"_s, app("Unfiled", "Science;"));
        write(share + u"/applications/tt-gnomeonly.desktop"_s, app("GnomeOnly", "Utility;", "OnlyShowIn=GNOME;\n"));
        write(share + u"/applications/tt-hidden.desktop"_s, app("Hidden", "Utility;"));
        write(share + u"/applications/tt-excluded.desktop"_s, app("Excluded", "Network;"));
        // kmenuedit: "Hidden entry" writes a local copy with NoDisplay;
        // removing an entry from a folder writes an Exclude in its menu file.
        write(localApps() + u"/tt-hidden.desktop"_s, app("Hidden", "Utility;", "NoDisplay=true\n"));
        write(localMenus() + u"/applications-kmenuedit.menu"_s, R"(<?xml version="1.0"?>
<Menu>
  <Name>Applications</Name>
  <Menu>
    <Name>Internet</Name>
    <Exclude><Filename>tt-excluded.desktop</Filename></Exclude>
  </Menu>
</Menu>
)");
    }

    void cleanupTestCase()
    {
        QFile::remove(localApps() + u"/tt-hidden.desktop"_s);
        QFile::remove(localMenus() + u"/applications-kmenuedit.menu"_s);
        QFile::remove(KSycoca::absoluteFilePath());
        delete systemDirs;
        systemDirs = nullptr;
    }

    void appsFollowTheMenu()
    {
        const std::vector<App> apps = appsFromKdeMenu();
        std::map<std::string, std::string> folderOf;
        for (const App &a : apps) {
            folderOf[a.id] = a.menuFolder;
        }
        const std::map<std::string, std::string> expected = {
            {"tt-browser", "Internet"},
            {"tt-editor", "Utilities"},
            {"tt-oddball", "Games"},
            {"tt-top", ""},
        };
        QCOMPARE(folderOf, expected);
    }

    void ringsFollowTheMenuFolders()
    {
        HomeEnvironment env;
        env.apps = appsFromKdeMenu();
        const auto menu = homeMenu(env);
        const MenuItem *apps = child(menu.root, "apps");
        QVERIFY(apps);
        using V = std::vector<std::string>;
        QCOMPARE(ids(child(*apps, "all")), (V{"app:tt-browser", "app:tt-editor", "app:tt-oddball", "app:tt-top"}));
        QCOMPARE(ids(child(*apps, "internet")), V{"app:tt-browser"});
        QCOMPARE(ids(child(*apps, "tools")), V{"app:tt-editor"});
        QCOMPARE(ids(child(*apps, "games")), (V{"app:tt-oddball", "app:tt-top"}));
        // Office by its categories alone; the menu filed it elsewhere.
        QVERIFY(child(*apps, "office"));
        QVERIFY(!child(*apps, "office")->enabled);
    }

    // Kept between summons, and read again as soon as the database is another
    // one: an app installed, edited or removed is there at the next look.
    void installedAppsAreKept()
    {
        const auto names = [](const InstalledApps::Found &found) {
            std::map<std::string, std::string> out;
            for (const App &a : found.apps) {
                out[a.id] = a.name;
            }
            return out;
        };
        // KService looks for changes at most every 1.5 s, and a database
        // younger than 2 s is not relied on.
        const auto settle = [] {
            QTest::qWait(2200);
        };
        InstalledApps installed;
        settle();
        QVERIFY(installed.now().fromMenu);
        QCOMPARE(installed.now().apps, appsFromKdeMenu());
        QCOMPARE(installed.reads(), 1);

        const QString added = systemDirs->path() + u"/share/applications/tt-added.desktop"_s;
        write(added, app("Added", "Utility;"));
        settle();
        QVERIFY(names(installed.now()).contains("tt-added"));
        // Just written: read once more, then kept again.
        settle();
        installed.now();
        const int reads = installed.reads();
        QCOMPARE(installed.now().apps, appsFromKdeMenu());
        QCOMPARE(installed.reads(), reads);

        // Edited, with an icon that is not there yet.
        const QString icon = systemDirs->path() + u"/tt-late.svg"_s;
        // Replaced, as installers and editors do: KService looks at the
        // folders, so a file written over in place is not seen by anyone.
        QVERIFY(QFile::remove(added));
        write(added, app("Renamed", "Utility;").replace("application-x-executable", icon.toUtf8()));
        settle();
        QCOMPARE(names(installed.now())["tt-added"], "Renamed");
        QCOMPARE(installed.now().apps, appsFromKdeMenu());
        settle();
        const auto iconOf = [&installed] {
            for (const App &a : installed.now().apps) {
                if (a.id == "tt-added") {
                    return QString::fromStdString(a.icon);
                }
            }
            return u"no app"_s;
        };
        QCOMPARE(iconOf(), QString());
        const int again = installed.reads();
        write(icon, "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"16\" height=\"16\"/>");
        QCOMPARE(iconOf(), icon); // the installer wrote it after the app
        QCOMPARE(installed.reads(), again);

        QVERIFY(QFile::remove(added));
        settle();
        QVERIFY(!names(installed.now()).contains("tt-added"));
    }

    // A folder the person made in kmenuedit is not one of Plasma's: the
    // app's categories decide its ring.
    void unknownFolderFallsBackToCategories()
    {
        App a;
        a.id = "x";
        a.categories = {"Network"};
        a.menuFolder = "My stuff";
        QCOMPARE(appGroupOf(a), AppGroup::Internet);
        a.menuFolder = "Multimedia";
        QCOMPARE(appGroupOf(a), AppGroup::Media);
    }
};

QTEST_MAIN(KdeMenuTest)
#include "kdemenu_test.moc"
