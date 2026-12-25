// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The home pie in the menu model (artbook rule 1.5): its eight slices, the
// Power actions and Favorites rings, dimmed placeholders, and every home slice
// that exists chosen the way each release 1 input row chooses (README, "Done
// when"): a stroke or clicks with the mouse and touchpad (node chains), the
// arrow keys and Enter on the keyboard (child rings), and the quick-selects.

#include "homemenu.h"
#include "textfold.h"

#include <menuformat.h>
#include <statemachine.h>

#include <QTest>

#include <algorithm>

using namespace ticktock::homesearch;
using namespace ticktock::pieengine;

namespace
{
const Rect screen{0, 0, 1920, 1080};

HomeEnvironment sampleEnvironment()
{
    HomeEnvironment env;
    env.apps = {
        {"org.kde.konsole", "Konsole", "utilities-terminal", "Terminal", {"System", "TerminalEmulator"}},
        {"org.kde.dolphin", "Dolphin", "system-file-manager", "File Manager", {"System", "FileManager"}},
        {"firefox", "Firefox", "firefox", "Web Browser", {"Network", "WebBrowser"}},
        {"org.kde.kate", "Kate", "kate", "Text Editor", {"Utility", "TextEditor"}},
        {"libreoffice-writer", "Writer", "libreoffice-writer", "Word Processor", {"Office", "WordProcessor"}},
        {"org.kde.elisa", "Elisa", "elisa", "Music Player", {"AudioVideo", "Audio"}},
        {"org.kde.kpat", "KPatience", "kpat", "Card Games", {"Game", "CardGame"}},
    };
    env.favorites = {"firefox", "org.kde.konsole", "firefox", "org.gone.App", "org.kde.kate"};
    env.fileManager = "org.kde.dolphin";
    env.recentApps = {"org.kde.kate", "org.gone.App", "firefox", "org.kde.kate"};
    env.power.hibernate = false;
    env.settingsModules = {"kcm_networkmanagement", "kcm_kscreen", "kcm_pulseaudio", "kcm_lookandfeel", "kcm_mouse"}; 
    return env;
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

std::vector<std::string> ids(const MenuItem &item)
{
    std::vector<std::string> out;
    for (const MenuItem &c : item.items) {
        out.push_back(c.id);
    }
    return out;
}

struct Recorder {
    std::vector<std::string> path;
    std::string action;
    int activations = 0;
    Callbacks callbacks()
    {
        Callbacks cb;
        cb.activated = [this](const std::vector<std::string> &p, const MenuItem &item) {
            path = p;
            action = item.action.type;
            ++activations;
        };
        return cb;
    }
};

// Every leaf of the menu, as indices from the top level down.
void leaves(const MenuItem &item, std::vector<std::size_t> &prefix, std::vector<std::vector<std::size_t>> &enabled, std::vector<std::vector<std::size_t>> &dimmed)
{
    for (std::size_t i = 0; i < item.items.size(); ++i) {
        prefix.push_back(i);
        const MenuItem &c = item.items[i];
        if (!c.enabled) {
            dimmed.push_back(prefix);
        } else if (c.isSubmenu()) {
            leaves(c, prefix, enabled, dimmed);
        } else {
            enabled.push_back(prefix);
        }
        prefix.pop_back();
    }
}

std::vector<std::string> idPath(const Menu &menu, const std::vector<std::size_t> &path)
{
    std::vector<std::string> out;
    const MenuItem *item = &menu.root;
    for (std::size_t i : path) {
        item = &item->items[i];
        out.push_back(item->id);
    }
    return out;
}

// A stroke at each level (the pie navigation rule, tick-tock-pie-engine#39:
// hold activate, move to the slice, release; movement alone never selects):
// pressed at the newest pie's hub, carried out along the slice well past the
// commit distance, released there. A submenu opens where the release is.
void stroke(PieStateMachine &pie, const std::vector<std::size_t> &path)
{
    for (std::size_t leg = 0; leg < path.size(); ++leg) {
        const PieGeometry &g = pie.levels().back().geometry;
        if (g.form == PieForm::List) {
            return; // a list (more than eight items) is clicked, not stroked
        }
        const std::size_t depth = pie.levels().size();
        const double angle = g.slices[path[leg]].center;
        const double reach = g.radius + pie.metrics().commitDistancePx() + 80;
        const Point start = g.center;
        Point p = start;
        pie.pointerPressed(p);
        for (int i = 1; i <= 20; ++i) {
            p = pointAt(start, angle, reach * i / 20.0);
            pie.pointerMoved(p);
            QCOMPARE(pie.levels().size(), depth); // moving only aims
        }
        pie.pointerReleased(p);
    }
}

// Mouse or touchpad after Meta, no button held: move to the slice, click
// (the pie navigation rule). Clicks: on each slice inside its band. Hover:
// the pointer carried far past the rim and the commit distance, where it only
// aims (no submenu opens and nothing runs on the move; tick-tock-pie-engine#39
// overrides #25's hover-open), then a click there, far past the drawn pie
// (rule 1.12). A submenu opens at the click.
void clicks(PieStateMachine &pie, const std::vector<std::size_t> &path, bool hover)
{
    for (std::size_t i : path) {
        const PieGeometry &g = pie.levels().back().geometry;
        if (g.form == PieForm::List) {
            // A list's rows (the engine's stand-in for the reel): the keys here.
            for (int n = 0; n < 64 && pie.aimed() != i; ++n) {
                pie.step(1);
            }
            pie.select();
            continue;
        }
        const std::size_t depth = pie.levels().size();
        if (hover) {
            // Past the drawn pie, but not on the previous pie's parent node
            // (a click there goes back a level).
            const Point p = pointAt(g.center, g.slices[i].center, g.radius * (1.6 + 0.3 * double(depth)));
            pie.pointerMoved(p);
            QCOMPARE(pie.levels().size(), depth); // hovering only aims
            QCOMPARE(pie.aimed().value_or(99), i);
            pie.pointerPressed(p);
            pie.pointerReleased(p);
        } else {
            const double band = (std::max(g.innerRadius, g.hubRadius) + g.radius) / 2;
            const Point p = pointAt(g.center, g.slices[i].center, band);
            pie.pointerMoved(p);
            pie.pointerPressed(p);
            pie.pointerReleased(p);
        }
    }
}

// Keyboard: arrow keys step to each slice (dimmed ones are skipped), Enter
// selects (child rings; rule 2.35).
void keys(PieStateMachine &pie, const std::vector<std::size_t> &path)
{
    for (std::size_t i : path) {
        for (int n = 0; n < 16 && pie.aimed() != i; ++n) {
            pie.step(1);
        }
        QVERIFY(pie.aimed() == i);
        pie.select();
    }
}
} // namespace

class HomeMenuTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void eightSlicesClockwiseFromTheTop()
    {
        const Menu menu = homeMenu(sampleEnvironment());
        QVERIFY(validate(menu).empty());
        QCOMPARE(menu.root.items.size(), 8u);
        const std::vector<std::string> expected = {"apps", "windows", "context", "table", "power", "settings", "music", "favorites"};
        QCOMPARE(ids(menu.root), expected);
        const std::vector<std::string> labels = {"Apps", "Windows", "Context", "Table", "Power actions", "Settings", "Music", "Favorites"};
        for (std::size_t i = 0; i < 8; ++i) {
            QCOMPARE(menu.root.items[i].label, labels[i]);
            QCOMPARE(std::string(HomeSliceIds[i]), expected[i]);
        }
        // Context at 3 o'clock, Power actions at 6 o'clock (rule 1.5).
        PieStateMachine pie;
        pie.summon(menu, {960, 540}, screen, Mode::NodeChain, true);
        QCOMPARE(pie.levels()[0].geometry.slices[2].center, 90.0);
        QCOMPARE(pie.levels()[0].geometry.slices[4].center, 180.0);
    }

    // Music: the control while a player is open; else it starts the default
    // music app, whose name the hub shows; else it is dimmed and says why
    // (integration, 2026-12-16).
    void musicInItsThreeStates()
    {
        HomeEnvironment env = sampleEnvironment();
        const MenuItem none = *child(homeMenu(env).root, "music");
        QVERIFY(!none.enabled);
        QCOMPARE(none.description, std::string("No music app"));
        QCOMPARE(none.spokenDescription(), std::string("No music app installed"));

        env.musicApp = "Elisa";
        const MenuItem app = *child(homeMenu(env).root, "music");
        QVERIFY(app.enabled);
        QCOMPARE(app.description, std::string("Open Elisa"));
        QCOMPARE(app.action.type, std::string(actions::OpenMusicApp));
        QVERIFY(!app.isControl());
        QVERIFY(app.action.stays); // until it has started, or the hub says it did not
        Recorder r;
        PieStateMachine pie({}, r.callbacks());
        pie.summon(homeMenu(env), {960, 540}, screen, Mode::NodeChain, true);
        QVERIFY(pie.quickSelect("Meta+M"));
        QCOMPARE(r.action, std::string(actions::OpenMusicApp));

        // Another component's fan closes as it hands the choice back.
        const MenuItem elsewhere = *child(menuForOthers(homeMenu(env), env).root, "music");
        QCOMPARE(elsewhere.action.type, std::string(actions::OpenMusicApp));
        QVERIFY(!elsewhere.action.stays);

        env.musicPlayer = true; // an open player comes before the app
        const Menu playing = homeMenu(env);
        const MenuItem player = *child(playing.root, "music");
        QVERIFY(player.action.type.empty() && player.enabled);
        QCOMPARE(player.control.type, ControlType::Music);
        env.musicPlayerName = "Firefox";
        const Menu others = menuForOthers(playing, env);
        const MenuItem window = *child(others.root, "music");
        QVERIFY(!window.isControl() && window.enabled);
        QCOMPARE(window.action.type, std::string(actions::OpenMusicPlayer));
        QCOMPARE(window.description, std::string("Open Firefox"));
        QVERIFY(choosableLeaf(others, {"music"}) && !choosableLeaf(playing, {"music"}));
        QCOMPARE(ids(others.root), ids(playing.root));
        const MenuReadResult read = readMenu(writeMenu(playing));
        QVERIFY(read.errors.empty() && read.menu && *read.menu == playing);

        // The same slot and slice in each: it can change under an open pie.
        for (const MenuItem &item : {none, app, player}) {
            QCOMPARE(item.id, std::string("music"));
            QCOMPARE(item.label, std::string("Music"));
            QCOMPARE(item.icon, std::string("tt-music"));
            QCOMPARE(item.shortcut, std::string("Meta+M"));
        }
        QCOMPARE(ids(playing.root), ids(homeMenu(sampleEnvironment()).root));
    }

    // The home pie's own slices draw the artbook's glyphs (edition 5.17, p. 18;
    // tick-tock-themes docs/icons.md): the top level, Apps, Power actions and
    // Settings ask only for tt- names, whether a slice is there or dimmed. The
    // apps inside them keep their own icons.
    void everyHomeSliceIsAnArtbookGlyph()
    {
        HomeEnvironment bare = sampleEnvironment();
        bare.systemSettings = false;
        bare.fileManager.clear();
        for (const Menu &menu : {homeMenu(sampleEnvironment()), homeMenu(bare)}) {
            for (const MenuItem &item : menu.root.items) {
                QVERIFY2(item.icon.rfind("tt-", 0) == 0, (item.id + ": " + item.icon).c_str());
            }
            for (const char *level : {"apps", "power", "settings"}) {
                for (const MenuItem &item : child(menu.root, level)->items) {
                    QVERIFY2(item.icon.rfind("tt-", 0) == 0, (std::string(level) + "/" + item.id + ": " + item.icon).c_str());
                }
            }
        }
        const Menu menu = homeMenu(sampleEnvironment());
        const MenuItem *apps = child(menu.root, "apps");
        const std::vector<std::pair<const char *, const char *>> expected{
            {"recent", "tt-recent"}, {"all", "tt-apps"},     {"files", "tt-files"},      {"internet", "tt-web"},
            {"office", "tt-office"}, {"media", "tt-play"},   {"games", "tt-gamepad"},    {"tools", "tt-tools"},
        };
        for (const auto &[id, icon] : expected) {
            QCOMPARE(child(*apps, id)->icon, std::string(icon));
        }
        const MenuItem *power = child(menu.root, "power");
        QCOMPARE(child(*power, "lock")->icon, std::string("tt-lockscreen"));
        QCOMPARE(child(*power, "shutdown")->icon, std::string("tt-power"));
        QCOMPARE(child(*child(menu.root, "settings"), "network")->icon, std::string("tt-wifi"));
    }

    void roundTripsThroughTheFormat()
    {
        const Menu menu = homeMenu(sampleEnvironment());
        const MenuReadResult r = readMenu(writeMenu(menu));
        QVERIFY(r.errors.empty());
        QVERIFY(r.menu.has_value());
        QVERIFY(*r.menu == menu);
    }

    void missingComponentsStayDimmedInPlace()
    {
        const Menu menu = homeMenu(sampleEnvironment());
        for (const char *id : {"windows", "context", "music"}) {
            const MenuItem *item = child(menu.root, id);
            QVERIFY(item);
            QVERIFY(!item->enabled);
            QVERIFY2(!item->description.empty(), id);
        }
        QVERIFY(child(menu.root, "table")->enabled);
        QCOMPARE(child(menu.root, "table")->shortcut, std::string("Meta+T")); // plate p. 58
        QCOMPARE(child(menu.root, "table")->action.type, std::string(actions::ShowTable));
        const MenuItem *settings = child(menu.root, "settings");
        // No Shell slice: Tick-Tock's pages are in Plasma's categories (2026-12-25).
        QVERIFY(!child(*settings, "shell"));
        QCOMPARE(ids(*settings), (std::vector<std::string>{"network", "display", "sound", "appearance", "input", "all"}));
        // An app without an icon gets the generic one.
        HomeEnvironment bare = sampleEnvironment();
        bare.apps.front().icon.clear();
        const Menu bareMenu = homeMenu(bare);
        const MenuItem *all = child(*child(bareMenu.root, "apps"), "all");
        QCOMPARE(child(*all, "app:" + bare.apps.front().id)->icon, std::string(GenericAppIcon));
        QCOMPARE(child(*all, "app:" + bare.apps.front().id)->kind, std::string("app")); // rule 1.3
        for (const MenuItem &favorite : child(bareMenu.root, "favorites")->items) {
            QCOMPARE(favorite.kind, std::string("app")); // the one not installed too
        }
        QCOMPARE(child(bareMenu.root, "table")->kind, std::string());
        QVERIFY(child(*settings, "network")->enabled);
        QCOMPARE(child(*settings, "network")->action.args.at("module"), std::string("kcm_networkmanagement"));
        QVERIFY(child(*settings, "input")->enabled);
        QCOMPARE(child(*settings, "input")->action.type, std::string(actions::OpenInputSettings));
        QCOMPARE(child(*settings, "all")->action.args.at("module"), std::string());
    }

    // Recent holds recently used apps, most recent first (maintainer
    // decision, 2026-11-30): uninstalled and repeated ones are left out, one
    // ring at most; dimmed with none, or when the history cannot be read.
    void recentRing()
    {
        HomeEnvironment env = sampleEnvironment();
        const Menu some = homeMenu(env);
        const MenuItem *recent = child(*child(some.root, "apps"), "recent");
        QVERIFY(recent->enabled);
        QCOMPARE(ids(*recent), (std::vector<std::string>{"app:org.kde.kate", "app:firefox"}));
        QCOMPARE(recent->items.front().action.type, std::string(actions::LaunchApp));
        QCOMPARE(recent->items.front().action.args.at("app"), std::string("org.kde.kate"));

        env.recentApps.clear();
        for (int i = 0; i < 3; ++i) {
            for (const App &a : sampleEnvironment().apps) {
                env.recentApps.push_back(a.id);
            }
        }
        const Menu many = homeMenu(env);
        recent = child(*child(many.root, "apps"), "recent");
        QCOMPARE(recent->items.size(), std::min(RecentAppsShown, env.apps.size()));
        QCOMPARE(recent->items.front().id, std::string("app:org.kde.konsole"));

        env.recentApps.clear();
        const Menu none = homeMenu(env);
        recent = child(*child(none.root, "apps"), "recent");
        QVERIFY(!recent->enabled);
        QCOMPARE(recent->description, std::string("No apps used yet"));

        env.recentApps = {"firefox"};
        env.recentKnown = false;
        const Menu unknown = homeMenu(env);
        recent = child(*child(unknown.root, "apps"), "recent");
        QVERIFY(!recent->enabled);
        QVERIFY(recent->items.empty());
        QVERIFY(validate(unknown).empty());
    }

    void powerActionsRing()
    {
        HomeEnvironment env = sampleEnvironment();
        const Menu first = homeMenu(env);
        const MenuItem *power = child(first.root, "power");
        const std::vector<std::string> expected = {"lock", "logout", "sleep", "hibernate", "restart", "shutdown"};
        QCOMPARE(ids(*power), expected);
        QVERIFY(!child(*power, "hibernate")->enabled);
        QCOMPARE(child(*power, "lock")->action.type, std::string(actions::Lock));
        QCOMPARE(child(*power, "shutdown")->action.type, std::string(actions::Shutdown));

        env.power.hibernate = true;
        env.power.shutdown = false;
        const Menu menu = homeMenu(env);
        power = child(menu.root, "power");
        QCOMPARE(ids(*power), expected); // slots never move
        QVERIFY(child(*power, "hibernate")->enabled);
        QVERIFY(!child(*power, "shutdown")->enabled);
    }

    void favoritesRing()
    {
        HomeEnvironment env = sampleEnvironment();
        const Menu first = homeMenu(env);
        const MenuItem *fav = child(first.root, "favorites");
        const std::vector<std::string> expected = {"app:firefox", "app:org.kde.konsole", "app:org.gone.App", "app:org.kde.kate"};
        QCOMPARE(ids(*fav), expected); // pinned order, duplicates once
        QVERIFY(!child(*fav, "app:org.gone.App")->enabled); // gone, but keeps its place
        QCOMPARE(child(*fav, "app:firefox")->action.args.at("app"), std::string("firefox"));
        QCOMPARE(child(*fav, "app:firefox")->label, std::string("Firefox"));

        env.favorites.clear();
        const Menu empty = homeMenu(env);
        QVERIFY(!child(empty.root, "favorites")->enabled);
        QVERIFY(child(empty.root, "favorites")->items.empty());
    }

    // The Timepiece's missing tools, line 16 (the maintainer approved,
    // 2026-12-22): Capture first in Tools, Spectacle's own actions, only
    // where Spectacle is installed.
    void captureInTools()
    {
        HomeEnvironment env = sampleEnvironment();
        QCOMPARE(ids(*child(*child(homeMenu(env).root, "apps"), "tools")), (std::vector<std::string>{"app:org.kde.kate", "app:org.kde.konsole"}));
        env.apps.push_back({"org.kde.spectacle", "Spectacle", "spectacle", "Screenshot Capture Utility", {"Utility", "X-KDE-Utilities-Desktop"}});
        const Menu menu = homeMenu(env);
        const MenuItem *tools = child(*child(menu.root, "apps"), "tools");
        QCOMPARE(ids(*tools), (std::vector<std::string>{"capture", "app:org.kde.kate", "app:org.kde.konsole", "app:org.kde.spectacle"}));
        const MenuItem *capture = child(*tools, "capture");
        QCOMPARE(ids(*capture), (std::vector<std::string>{"capture-region", "capture-window", "capture-screen", "record-region", "record-screen"}));
        const MenuItem *region = child(*capture, "capture-region");
        QCOMPARE(region->action.type, std::string(actions::LaunchApp));
        QCOMPARE(region->action.args.at("app"), std::string("org.kde.spectacle"));
        QCOMPARE(region->action.args.at("action"), std::string("RectangularRegionScreenShot"));
        QCOMPARE(child(*capture, "record-screen")->action.args.at("action"), std::string("RecordScreen"));
    }

    void appsRing()
    {
        HomeEnvironment env = sampleEnvironment();
        const Menu first = homeMenu(env);
        const MenuItem *apps = child(first.root, "apps");
        const std::vector<std::string> expected = {"recent", "all", "files", "internet", "office", "media", "games", "tools"};
        QCOMPARE(ids(*apps), expected);
        QCOMPARE(child(*apps, "files")->action.args.at("app"), std::string("org.kde.dolphin"));
        QCOMPARE(child(*apps, "all")->items.size(), env.apps.size());
        QCOMPARE(child(*apps, "all")->items.front().label, std::string("Dolphin")); // A to Z
        QCOMPARE(ids(*child(*apps, "internet")), std::vector<std::string>{"app:firefox"});
        QCOMPARE(ids(*child(*apps, "office")), std::vector<std::string>{"app:libreoffice-writer"});
        QCOMPARE(ids(*child(*apps, "media")), std::vector<std::string>{"app:org.kde.elisa"});
        QCOMPARE(ids(*child(*apps, "games")), std::vector<std::string>{"app:org.kde.kpat"});
        QCOMPARE(ids(*child(*apps, "tools")), (std::vector<std::string>{"app:org.kde.kate", "app:org.kde.konsole"})); // Dolphin is Files (LW-54)

        env.apps.erase(env.apps.begin() + 6); // no games
        env.fileManager.clear();
        const Menu menu = homeMenu(env);
        apps = child(menu.root, "apps");
        QCOMPARE(ids(*apps), expected);
        QVERIFY(!child(*apps, "games")->enabled);
        QVERIFY(!child(*apps, "games")->isSubmenu());
        QVERIFY(!child(*apps, "files")->enabled);
        QVERIFY(validate(menu).empty());
    }

    // Every home slice that exists, from each release 1 row: the same item
    // whichever way it is chosen; dimmed slices never run.
    void everySliceFromEveryRow_data()
    {
        QTest::addColumn<QString>("row");
        for (const char *row : {"mouse stroke", "touchpad stroke", "mouse clicks after Meta", "mouse hover after Meta", "keyboard"}) {
            QTest::newRow(row) << QString::fromLatin1(row);
        }
    }

    void everySliceFromEveryRow()
    {
        QFETCH(QString, row);
        const Menu menu = homeMenu(sampleEnvironment());
        std::vector<std::size_t> prefix;
        std::vector<std::vector<std::size_t>> enabled, dimmedPaths;
        leaves(menu.root, prefix, enabled, dimmedPaths);
        QVERIFY(enabled.size() > 20);
        QVERIFY(dimmedPaths.size() >= 5); // the sample's dimmed slices (Settings → Shell went on 2026-12-25)

        int checked = 0;
        for (const auto &path : enabled) {
            // Lists (All apps has fewer than nine here, so it is a ring) are
            // the engine's placeholder for the reel; the keys reach them all.
            Recorder rec;
            PieStateMachine pie({}, rec.callbacks());
            const bool keyboard = row == QLatin1String("keyboard");
            pie.summon(menu, {960, 540}, screen, keyboard ? Mode::ChildRing : Mode::NodeChain, true);
            if (row.endsWith(QLatin1String("stroke"))) {
                stroke(pie, path);
            } else if (row.startsWith(QLatin1String("mouse clicks"))) {
                clicks(pie, path, false);
            } else if (row.startsWith(QLatin1String("mouse hover"))) {
                clicks(pie, path, true);
            } else {
                keys(pie, path);
            }
            const std::vector<std::string> expected = idPath(menu, path);
            QVERIFY2(rec.activations == 1, qPrintable(QString::fromStdString(expected.back())));
            QCOMPARE(rec.path, expected);
            ++checked;
        }
        QCOMPARE(checked, int(enabled.size()));

        for (const auto &path : dimmedPaths) {
            Recorder rec;
            PieStateMachine pie({}, rec.callbacks());
            pie.summon(menu, {960, 540}, screen, Mode::NodeChain, true);
            stroke(pie, path);
            QCOMPARE(rec.activations, 0);
        }
    }

    // Ctrl, Alt and Meta quick-selects (rule 2.35): Meta+T chooses Table;
    // Meta+P opens Power actions; a dimmed slice's combination does nothing.
    void quickSelects()
    {
        const Menu menu = homeMenu(sampleEnvironment());
        Recorder rec;
        PieStateMachine pie({}, rec.callbacks());
        pie.summon(menu, {960, 540}, screen, Mode::ChildRing, true);
        QVERIFY(!pie.quickSelect("Meta+W")); // Windows is dimmed
        QVERIFY(pie.isOpen());
        QVERIFY(pie.quickSelect("Meta+P"));
        QCOMPARE(pie.levels().size(), 2u);
        pie.back();
        QVERIFY(pie.quickSelect("Meta+T"));
        QCOMPARE(rec.path, std::vector<std::string>{"table"});
        QVERIFY(!pie.isOpen());
    }

    // Opened from The Timepiece (rules 4.2, 4.13 to 4.15): the fan opens
    // toward the named side with its apex exactly at the widget, hubless, and
    // a stroke from the apex chooses as in the full pie.
    void anchoredFans_data()
    {
        QTest::addColumn<QString>("side");
        QTest::addColumn<double>("x");
        QTest::addColumn<double>("y");
        QTest::addColumn<int>("form");
        QTest::addColumn<double>("spanStart");
        QTest::newRow("top") << "top" << 960.0 << 1060.0 << int(PieForm::EdgeFan) << 270.0;
        QTest::newRow("bottom") << "bottom" << 960.0 << 20.0 << int(PieForm::EdgeFan) << 90.0;
        QTest::newRow("left") << "left" << 1900.0 << 540.0 << int(PieForm::EdgeFan) << 180.0;
        QTest::newRow("right") << "right" << 20.0 << 540.0 << int(PieForm::EdgeFan) << 0.0;
        QTest::newRow("top-left") << "top-left" << 1900.0 << 1060.0 << int(PieForm::CornerFan) << 270.0;
        QTest::newRow("top-right") << "top-right" << 20.0 << 1060.0 << int(PieForm::CornerFan) << 0.0;
        QTest::newRow("bottom-left") << "bottom-left" << 1900.0 << 20.0 << int(PieForm::CornerFan) << 180.0;
        QTest::newRow("bottom-right") << "bottom-right" << 20.0 << 20.0 << int(PieForm::CornerFan) << 90.0;
    }

    void anchoredFans()
    {
        QFETCH(QString, side);
        QFETCH(double, x);
        QFETCH(double, y);
        QFETCH(int, form);
        QFETCH(double, spanStart);
        const std::optional<Anchor> anchor = fanToward(side.toStdString());
        QVERIFY(anchor);
        QCOMPARE(int(anchor->form), form);
        QCOMPARE(anchor->spanStart, spanStart);
        QVERIFY(anchor->hubless);

        const Menu menu = homeMenu(sampleEnvironment());
        const std::size_t table = 3, power = 4;
        for (const std::vector<std::size_t> &path : {std::vector<std::size_t>{table}, std::vector<std::size_t>{power, 0}}) {
            Recorder rec;
            PieStateMachine pie({}, rec.callbacks());
            pie.summon(menu, {x, y}, screen, Mode::NodeChain, true, false, 1.0, anchor);
            const PieGeometry &g = pie.levels().front().geometry;
            QCOMPARE(int(g.form), form);
            QCOMPARE(g.spanStart, spanStart);
            QVERIFY(g.hubless);
            QCOMPARE(g.center.x, x);
            QCOMPARE(g.center.y, y);
            stroke(pie, path);
            QCOMPARE(rec.path, idPath(menu, path));
        }
    }

    // org.ticktock.Home's Activate: a path of ids reaches only enabled leaves.
    void choosableLeaves()
    {
        const Menu menu = homeMenu(sampleEnvironment());
        const MenuItem *table = choosableLeaf(menu, {"table"});
        QVERIFY(table);
        QCOMPARE(table->action.type, std::string(actions::ShowTable));
        QCOMPARE(choosableLeaf(menu, {"home", "table"}), table);
        const MenuItem *lock = choosableLeaf(menu, {"power", "lock"});
        QVERIFY(lock);
        QCOMPARE(lock->action.type, std::string(actions::Lock));
        const MenuItem *konsole = choosableLeaf(menu, {"favorites", "app:org.kde.konsole"});
        QVERIFY(konsole);
        QCOMPARE(konsole->action.args.at("app"), std::string("org.kde.konsole"));
        QVERIFY(!choosableLeaf(menu, {}));
        QVERIFY(!choosableLeaf(menu, {"home"}));
        QVERIFY(!choosableLeaf(menu, {"power"})); // a submenu
        QVERIFY(!choosableLeaf(menu, {"power", "hibernate"})); // dimmed
        QVERIFY(!choosableLeaf(menu, {"windows"})); // dimmed
        QVERIFY(!choosableLeaf(menu, {"favorites", "app:org.gone.App"})); // dimmed
        QVERIFY(!choosableLeaf(menu, {"power", "nothing"}));
        QVERIFY(!choosableLeaf(menu, {"table", "more"}));
    }

    // Artbook 5.13, rule 1.5: an app goes by its desktop entry's main
    // category, the first freedesktop.org main category it lists.
    void appsGoByTheirMainCategory_data()
    {
        QTest::addColumn<QString>("categories");
        QTest::addColumn<int>("group");
        QTest::newRow("Network") << "Network;WebBrowser" << int(AppGroup::Internet);
        QTest::newRow("Office") << "Office;WordProcessor" << int(AppGroup::Office);
        QTest::newRow("AudioVideo") << "AudioVideo;Player" << int(AppGroup::Media);
        QTest::newRow("Audio") << "Audio;Music" << int(AppGroup::Media);
        QTest::newRow("Video") << "Video" << int(AppGroup::Media);
        QTest::newRow("Graphics") << "Graphics;RasterGraphics" << int(AppGroup::Media);
        QTest::newRow("Game") << "Game;CardGame" << int(AppGroup::Games);
        QTest::newRow("Utility") << "Utility;TextEditor" << int(AppGroup::Tools);
        QTest::newRow("System") << "System;TerminalEmulator" << int(AppGroup::Tools);
        QTest::newRow("Development") << "Development;IDE" << int(AppGroup::Tools);
        QTest::newRow("Education, Science") << "Education;Science" << int(AppGroup::Office); // LW-54
        QTest::newRow("Settings") << "Settings;HardwareSettings" << int(AppGroup::None); // LW-54: the Settings slice's
        QTest::newRow("none") << "" << int(AppGroup::Tools);
        QTest::newRow("additional only") << "WebBrowser;Player" << int(AppGroup::Tools);
        QTest::newRow("additional first") << "X-KDE-Something;Game" << int(AppGroup::Games);
        QTest::newRow("first main wins") << "Development;Network" << int(AppGroup::Tools);
        QTest::newRow("first main wins 2") << "Network;Development" << int(AppGroup::Internet);
        QTest::newRow("Graphics before Office") << "Graphics;Office" << int(AppGroup::Media);
    }

    void appsGoByTheirMainCategory()
    {
        QFETCH(QString, categories);
        QFETCH(int, group);
        App app{"x", "X", "", "", {}};
        for (const QString &c : categories.split(u';', Qt::SkipEmptyParts)) {
            app.categories.push_back(c.toStdString());
        }
        QCOMPARE(int(appGroupOf(app)), group);
    }

    // Artbook 5.13, rule 1.5: Settings ▸ Input opens the page for the input
    // in use, or another input page when that one is not installed.
    void inputOpensThePageForTheInputInUse()
    {
        const std::set<std::string> all = {"kcm_mouse", "kcm_touchpad", "kcm_keyboard", "kcm_gamecontroller", "kcm_tablet", "kcm_touchscreen"};
        QCOMPARE(inputSettingsModule("mouse", all), std::string("kcm_mouse"));
        QCOMPARE(inputSettingsModule("touchpad", all), std::string("kcm_touchpad"));
        QCOMPARE(inputSettingsModule("keyboard", all), std::string("kcm_keyboard"));
        QCOMPARE(inputSettingsModule("game-controller", all), std::string("kcm_gamecontroller"));
        QCOMPARE(inputSettingsModule("pen", all), std::string("kcm_tablet"));
        QCOMPARE(inputSettingsModule("touch-screen", all), std::string("kcm_touchscreen"));
        QCOMPARE(inputSettingsModule("", all), std::string("kcm_mouse"));
        QCOMPARE(inputSettingsModule("unknown", all), std::string("kcm_mouse"));
        QCOMPARE(inputSettingsModule("pen", {"kcm_keyboard", "kcm_touchpad"}), std::string("kcm_touchpad"));
        QCOMPARE(inputSettingsModule("mouse", {}), std::string());

        HomeEnvironment env = sampleEnvironment();
        env.settingsModules = {"kcm_networkmanagement"};
        const Menu none = homeMenu(env);
        QVERIFY(!child(*child(none.root, "settings"), "input")->enabled);
        env.settingsModules = {"kcm_touchscreen"};
        const Menu one = homeMenu(env);
        QVERIFY(child(*child(one.root, "settings"), "input")->enabled);
    }

    // Windows opens the window overview when tick-tock-windows runs, and is
    // dimmed in its slot (the others keep their directions) when it does not.
    void windowsOpensTheOverview()
    {
        HomeEnvironment env = sampleEnvironment();
        const Menu without = homeMenu(env);
        QVERIFY(!child(without.root, "windows")->enabled);
        QVERIFY(!child(without.root, "windows")->description.empty());

        env.windowOverview = true;
        const Menu with = homeMenu(env);
        const MenuItem *windows = child(with.root, "windows");
        QVERIFY(windows->enabled);
        QVERIFY(!windows->isSubmenu());
        QCOMPARE(windows->action.type, std::string(actions::ShowWindowOverview));
        QCOMPARE(windows->shortcut, std::string("Meta+W"));
        QCOMPARE(ids(with.root), ids(without.root));
        QCOMPARE(choosableLeaf(with, {"windows"}), windows);
        QVERIFY(validate(with).empty());

        Recorder rec;
        PieStateMachine pie({}, rec.callbacks());
        pie.summon(with, {960, 540}, screen, Mode::NodeChain, true);
        stroke(pie, {1});
        QCOMPARE(rec.path, std::vector<std::string>{"windows"});
    }

    // Context (rule 1.5) opens the context pie of what is under the pointer
    // once tick-tock-context-pies runs; dimmed in its slot until then.
    void contextOpensTheContextPie()
    {
        HomeEnvironment env = sampleEnvironment();
        const Menu without = homeMenu(env);
        QVERIFY(!child(without.root, "context")->enabled);
        QVERIFY(!child(without.root, "context")->description.empty());

        env.contextPies = true;
        const Menu with = homeMenu(env);
        const MenuItem *context = child(with.root, "context");
        QVERIFY(context->enabled);
        QVERIFY(!context->isSubmenu());
        QCOMPARE(context->action.type, std::string(actions::ShowContext));
        QCOMPARE(context->shortcut, std::string("Meta+C"));
        QCOMPARE(ids(with.root), ids(without.root));
        QVERIFY(validate(with).empty());

        Recorder rec;
        PieStateMachine pie({}, rec.callbacks());
        pie.summon(with, {960, 540}, screen, Mode::NodeChain, true);
        stroke(pie, {2});
        QCOMPARE(rec.path, std::vector<std::string>{"context"});
    }

    void layoutArrangesTheSlices()
    {
        HomeEnvironment env;
        env.apps = {{"org.example.Quill", "Quill", "quill", "", {"Office"}}};
        env.layout = {"item:settings", "empty", "app:org.example.Quill.desktop", "folder:/srv/My%20Maps",
                      "item:power", "item:unknown", "item:settings", "app:org.example.Gone", "item:apps"};
        const Menu menu = homeMenu(env);
        QVERIFY(validate(menu).empty());
        const auto &s = menu.root.items;
        QCOMPARE(s.size(), 8u); // the ninth slot is cut
        QCOMPARE(s[0].id, "settings");
        QVERIFY(s[1].gap);
        QCOMPARE(s[2].id, "app:org.example.Quill");
        QCOMPARE(s[3].id, "folder:file:///srv/My%20Maps");
        QCOMPARE(s[3].label, "My Maps");
        QCOMPARE(s[3].action.type, "folder.open");
        QCOMPARE(s[4].id, "power");
        QVERIFY(s[5].gap); // unknown
        QVERIFY(s[6].gap); // repeated
        QVERIFY(!s[7].enabled && !s[7].gap); // not installed
    }

    void layoutWithoutAFixedSliceIsTheDefault()
    {
        HomeEnvironment env;
        const Menu def = homeMenu(env);
        for (const std::vector<std::string> &layout : {std::vector<std::string>{"item:power", "item:apps"}, {"empty", "empty"}}) {
            env.layout = layout;
            QVERIFY(homeMenu(env) == def);
        }
    }

    void unknownSidesOpenNothing()
    {
        for (const char *side : {"", "up", "Top", "center", "top left"}) {
            QVERIFY2(!fanToward(side), side);
        }
    }

    // LW-54: Tools is not a second All apps: settings apps are the Settings
    // slice's, the file manager is Files, Education and Science are Office.
    void toolsIsNotAllApps()
    {
        HomeEnvironment env;
        env.apps = {
            {"org.kde.dolphin", "Dolphin", "", "", {"Qt", "KDE", "System", "FileManager"}},
            {"org.kde.konsole", "Konsole", "", "", {"Qt", "KDE", "System", "TerminalEmulator"}},
            {"org.kde.kate", "Kate", "", "", {"Qt", "KDE", "Utility", "TextEditor"}},
            {"systemsettings", "System Settings", "", "", {"Qt", "KDE", "Settings"}},
            {"org.kde.kinfocenter", "Info Center", "", "", {"Qt", "KDE", "Settings", "System"}},
            {"org.kde.kalzium", "Kalzium", "", "", {"Qt", "KDE", "Education", "Science"}},
            {"org.kde.okular", "Okular", "", "", {"Qt", "KDE", "Graphics", "Office"}},
            {"firefox", "Firefox", "", "", {"Network", "WebBrowser"}},
            {"org.kde.elisa", "Elisa", "", "", {"AudioVideo", "Audio"}},
            {"libreoffice-writer", "Writer", "", "", {"Office"}},
        };
        env.fileManager = "org.kde.dolphin";
        const Menu menu = homeMenu(env);
        const MenuItem *apps = child(menu.root, "apps");
        const MenuItem *tools = child(*apps, "tools");
        std::vector<std::string> labels;
        for (const MenuItem &i : tools->items) {
            labels.push_back(i.label);
        }
        QCOMPARE(labels, (std::vector<std::string>{"Kate", "Konsole"}));
        for (const char *group : {"internet", "office", "media", "games", "tools"}) {
            QVERIFY2(child(*apps, group)->items.size() * 2 <= env.apps.size(), group);
        }
        QCOMPARE(child(*apps, "all")->items.size(), env.apps.size()); // every app is still in All apps
        QCOMPARE(appGroupOf(env.apps[5]), AppGroup::Office);
        QCOMPARE(appGroupOf(env.apps[3]), AppGroup::None);
    }

    // HS-11: A to Z as a reader expects it, accents and capitals aside.
    void allAppsSortBeyondAscii()
    {
        HomeEnvironment env;
        env.apps = {{"z", "Zed", "", "", {"Utility"}}, {"e", "Écran", "", "", {"Utility"}}, {"a", "apple", "", "", {"Utility"}},
                    {"l", "Łódź maps", "", "", {"Utility"}}, {"s", "Straße", "", "", {"Utility"}}, {"m", "Mail", "", "", {"Utility"}}};
        const Menu menu = homeMenu(env);
        std::vector<std::string> labels;
        for (const MenuItem &i : child(*child(menu.root, "apps"), "all")->items) {
            labels.push_back(i.label);
        }
        QCOMPARE(labels, (std::vector<std::string>{"apple", "Écran", "Łódź maps", "Mail", "Straße", "Zed"}));
        QCOMPARE(sortKey("ŁÓDŹ Straße Æsir"), std::string("lodz strasse aesir"));
        QCOMPARE(foldCase("ÉCRAN Ÿ İ"), std::string("écran ÿ i"));
        QCOMPARE(foldCase(std::string("\xff\xc3")), std::string("\xff\xc3")); // not UTF-8: left as it is
    }
};

QTEST_GUILESS_MAIN(HomeMenuTest)
#include "homemenu_test.moc"
