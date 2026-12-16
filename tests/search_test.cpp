// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The search overlay's model (artbook rules 2.44 to 2.49, plates pp. 58 to
// 62): grouping by source, an open window above its app, the best match,
// answers, a context pie's target, and the field's keys. The KRunner orders
// used here are the ones measured with tests/probe (docs/status.md).

#include "homemenu.h"
#include "search.h"

#include <QTest>

using namespace ticktock::homesearch;

namespace
{
Result krunner(const std::string &runner, const std::string &category, const std::string &text, double catRel, double rel, int row)
{
    Result r;
    r.source = sourceOfRunner(runner, category);
    r.category = category;
    r.text = text;
    r.categoryRelevance = catRel;
    r.relevance = rel;
    r.sourceRow = row;
    return r;
}

Result window(const std::string &title, const std::string &app, double catRel, int row)
{
    Result r = krunner("windows", "Windows", title, catRel, 0.7, row);
    r.appId = app;
    return r;
}

Result app(const std::string &name, const std::string &id, double catRel, int row)
{
    Result r = krunner("krunner_services", "Applications", name, catRel, 100, row);
    r.appId = id;
    return r;
}

std::vector<std::string> order(const Arrangement &a)
{
    std::vector<std::string> out;
    for (const Group &g : a.groups) {
        for (const Result &r : g.results) {
            out.push_back(r.text);
        }
    }
    return out;
}

std::vector<Source> groups(const Arrangement &a)
{
    std::vector<Source> out;
    for (const Group &g : a.groups) {
        out.push_back(g.source);
    }
    return out;
}

HomeEnvironment env()
{
    HomeEnvironment e;
    e.apps = {{"org.kde.konsole", "Konsole", "utilities-terminal", "Terminal", {"System"}}};
    e.favorites = {"org.kde.konsole"};
    e.settingsModules = {"kcm_kscreen"};
    return e;
}
} // namespace

class SearchTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void runnerSources()
    {
        QCOMPARE(sourceOfRunner("windows", "Windows"), Source::Windows);
        QCOMPARE(sourceOfRunner("krunner_services", "Applications"), Source::Apps);
        QCOMPARE(sourceOfRunner("krunner_services", "System Settings"), Source::Settings);
        QCOMPARE(sourceOfRunner("krunner_systemsettings", "System Settings"), Source::Settings);
        QCOMPARE(sourceOfRunner("baloosearch", "Documents"), Source::Files);
        QCOMPARE(sourceOfRunner("calculator", "Calculator"), Source::Answers);
        QCOMPARE(sourceOfRunner("krunner_webshortcuts", "Web"), Source::Web);
        QCOMPARE(sourceOfRunner("org.example.thirdparty", "Notes"), Source::Other);
        QCOMPARE(appIdFromMatchData("applications:org.ticktock.Tidewatch.desktop"), std::string("org.ticktock.Tidewatch"));
        QCOMPARE(appIdFromMatchData("5"), std::string());
        QCOMPARE(windowIdFromMatchId("windows_0_{e9c19482-b5eb-48c4-ad4d-47855d719d92}"), std::string("{e9c19482-b5eb-48c4-ad4d-47855d719d92}"));
        QCOMPARE(windowIdFromMatchId("krunner_keys"), std::string());
    }

    // "tide": KRunner already puts the window first (its title matches).
    void windowFirstWhenKRunnerSaysSo()
    {
        const Arrangement a = arrange({window("Tide tables", "org.ticktock.Tidewatch", 100, 0), app("Tidewatch", "org.ticktock.Tidewatch", 50, 1),
                                       app("Qt V4L2 video capture utility", "qvidcap", 50, 2)});
        QVERIFY(a.hasBest());
        QCOMPARE(a.best()->text, std::string("Tide tables"));
        QCOMPARE(groups(a), (std::vector<Source>{Source::Windows, Source::Apps}));
    }

    // "tidewatch": KRunner ranks the app above its own open window; the
    // overlay puts the window first, so Enter switches to it (rule 2.45).
    void openWindowAboveItsApp()
    {
        const Arrangement a = arrange({app("Tidewatch", "org.ticktock.Tidewatch", 100, 0), window("Tide tables", "org.ticktock.Tidewatch", 30, 1)});
        QCOMPARE(a.best()->text, std::string("Tide tables"));
        QCOMPARE(a.best()->sourceRow, 1);
        QCOMPARE(order(a), (std::vector<std::string>{"Tide tables", "Tidewatch"}));

        // A window of another app does not jump.
        const Arrangement b = arrange({app("Tidewatch", "org.ticktock.Tidewatch", 100, 0), window("Tide notes", "org.kde.kate", 30, 1)});
        QCOMPARE(b.best()->text, std::string("Tidewatch"));
        QCOMPARE(groups(b), (std::vector<Source>{Source::Apps, Source::Windows}));
    }

    // Plate p. 59: open windows, files, settings and the web, each its own
    // group; the web last; the best match's group on top.
    void groupedBySourceWebLast()
    {
        const Arrangement a = arrange({krunner("krunner_webshortcuts", "Web", "Search the web for tide tables", 100, 1, 0),
                                       krunner("krunner_systemsettings", "System Settings", "Date & Time", 30, 0.5, 1),
                                       krunner("baloosearch", "Documents", "tide-tables.pdf", 50, 0.9, 2),
                                       window("Tide tables — Browser", "firefox", 100, 3), krunner("org.example.notes", "Notes", "Tides", 20, 0.4, 4)});
        // KRunner's first row is the web, but the web stays last; the best
        // match is the next row, and the rest keep rule 2.45's order.
        QCOMPARE(groups(a), (std::vector<Source>{Source::Settings, Source::Windows, Source::Files, Source::Other, Source::Web}));
        QCOMPARE(a.best()->text, std::string("Date & Time"));
        QCOMPARE(arrange({krunner("krunner_webshortcuts", "Web", "Search the web", 100, 1, 0)}).best()->source, Source::Web);
        const Arrangement b = arrange({window("Tide tables — Browser", "firefox", 100, 0), krunner("baloosearch", "Documents", "tide-tables.pdf", 50, 0.9, 1),
                                       krunner("krunner_webshortcuts", "Web", "Search the web", 30, 1, 2),
                                       krunner("krunner_systemsettings", "System Settings", "Date & Time", 30, 0.5, 3)});
        QCOMPARE(groups(b), (std::vector<Source>{Source::Windows, Source::Files, Source::Settings, Source::Web}));
        QCOMPARE(b.best()->text, std::string("Tide tables — Browser"));
        QCOMPARE(b.size(), 4u);
    }

    // Plate p. 60: a sum answers as the best match (rule 2.47).
    void answersAreTheBestMatch()
    {
        const Arrangement a = arrange({app("Calculator", "org.kde.kcalc", 100, 0), krunner("calculator", "Calculator", "5", 70, 0.7, 1)});
        QCOMPARE(a.best()->text, std::string("5"));
        QCOMPARE(a.best()->source, Source::Answers);
    }

    // The plan's "inline answers for arithmetic and units" (rule 2.47): the
    // unit converter, Qalculate and the date and time runner answer as the
    // calculator does. A conversion is the best match over an app KRunner
    // ranks higher, and Enter copies it and closes.
    void unitsAnswerToo()
    {
        QCOMPARE(sourceOfRunner("unitconverter", "Unit Conversion"), Source::Answers);
        QCOMPARE(sourceOfRunner("krunner_unitconverter", "Unit Conversion"), Source::Answers);
        QCOMPARE(sourceOfRunner("org.kde.qalculate", "Calculator"), Source::Answers);
        QCOMPARE(sourceOfRunner("org.kde.datetime", "Date and Time"), Source::Answers);

        const Arrangement a = arrange({app("Kilometers", "org.example.Kilometers", 100, 0),
                                       krunner("unitconverter", "Unit Conversion", "1,000 m", 60, 0.9, 1),
                                       krunner("unitconverter", "Unit Conversion", "0.621 mi", 60, 0.8, 2)});
        QCOMPARE(a.best()->text, std::string("1,000 m"));
        QCOMPARE(a.best()->source, Source::Answers);
        QCOMPARE(groups(a).front(), Source::Answers); // the best match's group first

        SearchSession s;
        s.start("1");
        s.setArrangement(a);
        const Outcome o = s.key({Key::Enter, {}});
        QCOMPARE(o.kind, Outcome::CopyAnswer);
        QCOMPARE(o.result->text, std::string("1,000 m"));
    }

    // Plate p. 58: typing T finds the home pie's own Table slice, with its
    // quick-select; the home pie's apps are left to KRunner.
    void shellSlicesAreFound()
    {
        const auto menu = homeMenu(env());
        const std::vector<Result> t = searchMenu(menu, "t", Source::Shell, {actions::LaunchApp});
        QVERIFY(!t.empty());
        QCOMPARE(t.front().text, std::string("Table"));
        QCOMPARE(t.front().shortcut, std::string("Meta+T"));
        QCOMPARE(t.front().actionType, std::string(actions::ShowTable));
        QCOMPARE(t.front().path, std::vector<std::string>{"table"});
        for (const Result &r : t) {
            QVERIFY(r.actionType != actions::LaunchApp);
        }

        const std::vector<Result> lock = searchMenu(menu, "LO", Source::Shell);
        QCOMPARE(lock.size(), 2u); // Lock, Log out
        QCOMPARE(lock.front().text, std::string("Lock"));
        QCOMPARE(lock.front().subtext, std::string("Power actions"));
        QCOMPARE(lock.front().path, (std::vector<std::string>{"power", "lock"}));

        QVERIFY(searchMenu(menu, "music", Source::Shell).empty()); // dimmed
        // A control that opens in the pie's place is found too, with no action
        // (choosing it opens it there); not in another component's pie.
        HomeEnvironment playing;
        playing.musicPlayer = true;
        const auto withPlayer = homeMenu(playing);
        const std::vector<Result> music = searchMenu(withPlayer, "music", Source::Shell);
        QCOMPARE(music.size(), 1u);
        QVERIFY(music.front().actionType.empty());
        QCOMPARE(music.front().path, std::vector<std::string>{"music"});
        QVERIFY(searchMenu(withPlayer, "music", Source::Target).empty());
        // LW-57: the home pie's rings are found too, with no action (choosing
        // one opens the pie there); a context pie's own are not.
        const std::vector<Result> favo = searchMenu(menu, "favo", Source::Shell);
        QCOMPARE(favo.size(), 1u);
        QCOMPARE(favo.front().text, std::string("Favorites"));
        QCOMPARE(favo.front().actionType, std::string());
        QCOMPARE(favo.front().path, std::vector<std::string>{"favorites"});
        const std::vector<Result> power = searchMenu(menu, "power", Source::Shell);
        QVERIFY(!power.empty());
        QCOMPARE(power.front().text, std::string("Power actions"));
        QVERIFY(searchMenu(menu, "favo", Source::Target).empty());
        // LW-64: a slice with no icon of its own shows its ring's.
        ticktock::pieengine::Menu link;
        link.root.id = "link";
        ticktock::pieengine::MenuItem ring;
        ring.id = "copy";
        ring.label = "Copy";
        ring.icon = "edit-copy";
        ticktock::pieengine::MenuItem slice;
        slice.id = "location";
        slice.label = "Copy Link Location";
        slice.action.type = "qt.action";
        ring.items.push_back(slice);
        link.root.items.push_back(ring);
        const std::vector<Result> loc = searchMenu(link, "copy link", Source::Target);
        QCOMPARE(loc.size(), 1u);
        QCOMPARE(loc.front().icon, std::string("edit-copy"));
        QCOMPARE(sourceOfRunner("krunner_sessions", "Session"), Source::Settings);
        QCOMPARE(searchMenu(menu, "display", Source::Shell).size(), 1u);
        QVERIFY(searchMenu(menu, "", Source::Shell).empty());

        // KRunner's results first, the shell's slices after (plate p. 58:
        // Terminal is the best match, Table is found too).
        std::vector<Result> ranked = {app("Konsole", "org.kde.konsole", 100, 0)};
        for (const Result &r : t) {
            ranked.push_back(r);
        }
        const Arrangement a = arrange(ranked);
        QCOMPARE(a.best()->text, std::string("Konsole"));
        QCOMPARE(groups(a), (std::vector<Source>{Source::Apps, Source::Shell}));
    }

    // Plate p. 61: typed into a context pie, its target's own actions come
    // first, then the rest.
    void targetFirst()
    {
        ticktock::pieengine::Menu file;
        file.root.id = "file";
        file.root.label = "tide-tables.pdf";
        auto add = [](ticktock::pieengine::MenuItem &parent, std::string id, std::string label) -> ticktock::pieengine::MenuItem & {
            ticktock::pieengine::MenuItem item;
            item.id = std::move(id);
            item.label = std::move(label);
            item.action.type = "file." + item.id;
            parent.items.push_back(item);
            return parent.items.back();
        };
        add(file.root, "open", "Open");
        add(file.root, "share", "Share");
        ticktock::pieengine::MenuItem &more = add(file.root, "more", "More");
        more.action = {};
        add(more, "shred", "Shred securely");
        const std::vector<Result> sh = searchMenu(file, "sh", Source::Target);
        QCOMPARE(sh.size(), 2u); // Share, and Shred inside a submenu
        std::vector<Result> ranked = {app("Shotwell", "org.gnome.Shotwell", 100, 0)};
        ranked.insert(ranked.end(), sh.begin(), sh.end());
        const Arrangement a = arrange(ranked);
        QCOMPARE(a.best()->text, std::string("Share"));
        QCOMPARE(groups(a), (std::vector<Source>{Source::Target, Source::Apps}));
    }

    // Typed into a context pie over files: the apps that open them, as the
    // "Open with" group, after the target's own actions and before the rest;
    // the preferred app first among names that match alike.
    void openWithAfterTheTarget()
    {
        const std::vector<OpenWithApp> apps = {
            {"org.kde.okular", "Okular", "Document Viewer", "okular"},
            {"org.kde.kate", "Kate", "Advanced Text Editor", "kate"},
            {"org.kde.kwrite", "KWrite", "Text Editor", "kwrite"},
            {"firefox", "Firefox", "Web Browser", "firefox"},
        };
        const std::vector<Result> k = searchOpenWith(apps, "k");
        QCOMPARE(k.size(), 3u);
        QCOMPARE(k[0].text, std::string("Kate")); // the system's order among equals
        QCOMPARE(k[0].appId, std::string("org.kde.kate"));
        QCOMPARE(k[1].text, std::string("KWrite"));
        QCOMPARE(k[2].text, std::string("Okular")); // contains it: last
        const std::vector<Result> text = searchOpenWith(apps, "text");
        QCOMPARE(text.size(), 2u); // by generic name: one that starts with it first
        QCOMPARE(text[0].text, std::string("KWrite"));
        QCOMPARE(text[1].text, std::string("Kate"));
        QCOMPARE(text[1].subtext, std::string("Advanced Text Editor"));
        QVERIFY(searchOpenWith(apps, "").empty());
        QVERIFY(searchOpenWith(apps, "zzz").empty());

        // No action of the target matches "ka": Open with's Kate is the best
        // match, over an app KRunner ranks higher.
        std::vector<Result> ranked = {app("Kalzium", "org.kde.kalzium", 100, 0)};
        const std::vector<Result> ka = searchOpenWith(apps, "ka");
        ranked.insert(ranked.begin(), ka.begin(), ka.end());
        const Arrangement a = arrange(ranked);
        QCOMPARE(a.best()->text, std::string("Kate"));
        QCOMPARE(groups(a), (std::vector<Source>{Source::OpenWith, Source::Apps}));
        QCOMPARE(a.groups.front().title, std::string("Open with"));

        // A matching action of the target still comes first.
        Result share;
        share.source = Source::Target;
        share.text = "Kalimba share";
        std::vector<Result> withTarget = {share};
        withTarget.insert(withTarget.end(), ranked.begin(), ranked.end());
        const Arrangement b = arrange(withTarget);
        QCOMPARE(b.best()->text, std::string("Kalimba share"));
        QCOMPARE(groups(b), (std::vector<Source>{Source::Target, Source::OpenWith, Source::Apps}));
    }

    void disabledIsNeverBest()
    {
        Result off = app("Gone", "org.gone", 100, 0);
        off.enabled = false;
        const Arrangement a = arrange({off, app("Here", "org.here", 50, 1)});
        QCOMPARE(a.best()->text, std::string("Here"));
        QVERIFY(!arrange({off}).hasBest());
        QVERIFY(!arrange({}).hasBest());
    }

    void prefixBeatsSubstringForBestMatch()
    {
        // Typing "d": KRunner ranks "Videos" first, but only a mid-word match.
        const std::vector<Result> ranked = {krunner("locations", "Places", "Videos", 90, 1, 0),
                                            krunner("baloosearch", "Documents", "Downloads", 80, 0.9, 1),
                                            krunner("baloosearch", "Documents", "Desktop", 80, 0.8, 2), app("Dolphin", "org.kde.dolphin", 100, 3)};
        const Arrangement a = arrange(ranked, "d");
        QCOMPARE(a.best()->text, std::string("Dolphin"));
        // Without an app, the first prefix match wins, not the substring one.
        const Arrangement b = arrange({ranked[0], ranked[1], ranked[2]}, "d");
        QCOMPARE(b.best()->text, std::string("Downloads"));
        // A word start beats a mid-word match, and with only substring matches the ranking stands.
        const Arrangement c = arrange({krunner("locations", "Places", "Videos", 90, 1, 0), krunner("baloosearch", "Documents", "My Docs", 80, 0.9, 1)}, "d");
        QCOMPARE(c.best()->text, std::string("My Docs"));
        const Arrangement d = arrange({krunner("locations", "Places", "Videos", 90, 1, 0), krunner("baloosearch", "Documents", "Pictures", 80, 0.9, 1)}, "d");
        QCOMPARE(d.best()->text, std::string("Videos"));
    }

    void windowStaysAboveItsAppWithQuery()
    {
        // "tide": the app starts with it, its window's title only has it mid-word.
        const Arrangement a = arrange({app("Tidewatch", "org.ticktock.Tidewatch", 100, 0), window("My notes on tide", "org.ticktock.Tidewatch", 90, 1)}, "tide");
        QCOMPARE(a.best()->text, std::string("My notes on tide"));
        QCOMPARE(a.groups.front().source, Source::Windows);
        const Arrangement b = arrange({app("Tidewatch", "org.ticktock.Tidewatch", 100, 0), window("Chart", "org.ticktock.Tidewatch", 90, 1)}, "tide");
        QCOMPARE(b.best()->text, std::string("Chart"));
    }

    // HS-11: "é" is a prefix of "Écran", and a letter of a word before the
    // query makes it no word start.
    void matchingBeyondAscii()
    {
        const Arrangement a = arrange({app("Paramètres", "x.params", 100, 0), app("Écran", "x.ecran", 100, 1)}, "é");
        QCOMPARE(a.best()->text, std::string("Écran"));
        const Arrangement b = arrange({app("Résumé", "x.resume", 100, 0), app("Le sumé", "x.le", 100, 1)}, "sumé");
        QCOMPARE(b.best()->text, std::string("Le sumé"));
    }

    // ---- the field and its keys ----

    // HS-17: Ctrl+Backspace deletes a word, Ctrl+A selects the query (the
    // next key replaces it, Backspace empties the field), both staying in
    // the search.
    void fieldEditing()
    {
        SearchSession s;
        s.start("tide ");
        s.key({Key::Text, "tables"});
        QCOMPARE(s.key({Key::DeleteWord, {}}).kind, Outcome::QueryChanged);
        QCOMPARE(s.query(), std::string("tide "));
        s.key({Key::DeleteWord, {}});
        QCOMPARE(s.query(), std::string());
        QCOMPARE(s.key({Key::DeleteWord, {}}).kind, Outcome::None); // an empty field stays
        QVERIFY(s.active());

        s.key({Key::Text, "harb"});
        QCOMPARE(s.key({Key::SelectAll, {}}).kind, Outcome::Moved);
        QVERIFY(s.allSelected());
        s.key({Key::Text, "k"});
        QCOMPARE(s.query(), std::string("k"));
        QVERIFY(!s.allSelected());
        s.key({Key::SelectAll, {}});
        QCOMPARE(s.key({Key::Backspace, {}}).kind, Outcome::QueryChanged);
        QCOMPARE(s.query(), std::string());
        QVERIFY(s.active()); // emptied, not back to the pie
        QCOMPARE(s.key({Key::SelectAll, {}}).kind, Outcome::None); // nothing to select
        s.key({Key::Text, "ab"});
        s.key({Key::SelectAll, {}});
        s.key({Key::Down, {}}); // another key ends the selection
        s.key({Key::Text, "c"});
        QCOMPARE(s.query(), std::string("abc"));
    }

    void typingAndBackToThePie()
    {
        SearchSession s;
        QVERIFY(!s.active());
        s.start("t");
        QVERIFY(s.active());
        QCOMPARE(s.query(), std::string("t"));
        QCOMPARE(s.key({Key::Text, "e"}).kind, Outcome::QueryChanged);
        QCOMPARE(s.query(), std::string("te"));
        QCOMPARE(s.key({Key::Backspace, {}}).kind, Outcome::QueryChanged);
        QCOMPARE(s.key({Key::Backspace, {}}).kind, Outcome::QueryChanged);
        QCOMPARE(s.query(), std::string());
        QVERIFY(s.active()); // the empty field stays
        // Backspace on an empty field brings back the pie (rule 2.49).
        QCOMPARE(s.key({Key::Backspace, {}}).kind, Outcome::RestorePie);
        QVERIFY(!s.active());

        s.start("x");
        QCOMPARE(s.key({Key::Escape, {}}).kind, Outcome::RestorePie);
        QVERIFY(!s.active());
        QCOMPARE(s.key({Key::Text, "y"}).kind, Outcome::None);

        s.start("\xc3\xa9"); // é, two bytes
        s.key({Key::Text, "a"});
        s.key({Key::Backspace, {}});
        s.key({Key::Backspace, {}});
        QCOMPARE(s.query(), std::string());
    }

    void chipGoesBeforeThePieComesBack()
    {
        SearchSession s;
        s.start("s", "tide-tables.pdf");
        QVERIFY(s.hasChip());
        s.key({Key::Text, "h"});
        s.key({Key::Backspace, {}});
        s.key({Key::Backspace, {}});
        QVERIFY(s.hasChip());
        // Backspace past the first letter removes the chip (rule 2.48)...
        QCOMPARE(s.key({Key::Backspace, {}}).kind, Outcome::QueryChanged);
        QVERIFY(!s.hasChip());
        QVERIFY(s.active());
        // ...and on the empty field brings back the pie.
        QCOMPARE(s.key({Key::Backspace, {}}).kind, Outcome::RestorePie);
    }

    // LW-42: an app's actions from the global shortcuts runner are listed
    // with the apps, not under Settings.
    void shortcutActionsAreApps()
    {
        QCOMPARE(sourceOfRunner("krunner_keys", "Global Shortcuts"), Source::Apps);
        const Arrangement a = arrange({krunner("krunner_keys", "Global Shortcuts", "Open New Window - Konsole", 30, 0.5, 0),
                                       krunner("krunner_systemsettings", "System Settings", "Keyboard", 30, 0.4, 1)},
                                      "open");
        QCOMPARE(a.groups.front().source, Source::Apps);
        QCOMPARE(a.groups.front().results.front().text, std::string("Open New Window - Konsole"));
    }

    void enterRunsTheBestMatch()
    {
        SearchSession s;
        s.start("t");
        QCOMPARE(s.key({Key::Enter, {}}).kind, Outcome::None); // nothing yet
        s.setArrangement(arrange({app("Tidewatch", "org.ticktock.Tidewatch", 100, 0), window("Tide tables", "org.ticktock.Tidewatch", 30, 1)}));
        const Outcome o = s.key({Key::Enter, {}});
        QCOMPARE(o.kind, Outcome::Run);
        QCOMPARE(o.result->text, std::string("Tide tables"));
        QCOMPARE(o.action, -1);

        s.start("2");
        s.setArrangement(arrange({krunner("calculator", "Calculator", "5", 70, 0.7, 0)}));
        const Outcome c = s.key({Key::Enter, {}});
        QCOMPARE(c.kind, Outcome::CopyAnswer); // rule 2.47
        QCOMPARE(c.result->text, std::string("5"));
    }

    void upDownTabRightLeft()
    {
        Result withActions = app("Konsole", "org.kde.konsole", 100, 0);
        withActions.actions = {"New Window", "New Tab"};
        const Arrangement a = arrange({withActions, app("Kate", "org.kde.kate", 100, 1),
                                       krunner("krunner_systemsettings", "System Settings", "Keyboard", 30, 0.5, 2),
                                       krunner("krunner_systemsettings", "System Settings", "Key Bindings", 30, 0.4, 3)});
        SearchSession s;
        s.start("k");
        s.setArrangement(a);
        QCOMPARE(s.selected()->text, std::string("Konsole"));
        QCOMPARE(s.key({Key::Up, {}}).kind, Outcome::None);
        QCOMPARE(s.key({Key::Down, {}}).kind, Outcome::Moved);
        QCOMPARE(s.selected()->text, std::string("Kate"));
        s.key({Key::Down, {}}); // into the next group
        QCOMPARE(s.selected()->text, std::string("Keyboard"));
        s.key({Key::Down, {}});
        QCOMPARE(s.key({Key::Down, {}}).kind, Outcome::None); // last row
        s.key({Key::Up, {}});
        s.key({Key::Up, {}});
        QCOMPARE(s.selected()->text, std::string("Kate"));

        // Tab jumps to the next group, wrapping round.
        s.key({Key::Tab, {}});
        QCOMPARE(s.selected()->text, std::string("Keyboard"));
        s.key({Key::Tab, {}});
        QCOMPARE(s.selected()->text, std::string("Konsole"));
        s.key({Key::BackTab, {}});
        QCOMPARE(s.selected()->text, std::string("Keyboard"));
        s.key({Key::Tab, {}});

        // New results for the same query keep the moved selection.
        s.key({Key::Down, {}});
        QCOMPARE(s.selected()->text, std::string("Kate"));
        s.setArrangement(a);
        QCOMPARE(s.selected()->text, std::string("Kate"));
        s.key({Key::Up, {}});

        // Right shows the actions, Right again steps, Left back, Left hides.
        QCOMPARE(s.key({Key::Right, {}}).kind, Outcome::Moved);
        QVERIFY(s.actionsShown());
        QCOMPARE(s.actionIndex(), 0);
        s.key({Key::Right, {}});
        QCOMPARE(s.actionIndex(), 1);
        QCOMPARE(s.key({Key::Right, {}}).kind, Outcome::None);
        const Outcome run = s.key({Key::Enter, {}});
        QCOMPARE(run.kind, Outcome::Run);
        QCOMPARE(run.action, 1);
        // A click on an action button runs that one (rule 2.46).
        QCOMPARE(s.activateAction(5).kind, Outcome::None);
        QCOMPARE(s.activateAction(1).action, 1);
        s.key({Key::Left, {}});
        QCOMPARE(s.actionIndex(), 0);
        s.key({Key::Left, {}});
        QVERIFY(!s.actionsShown());
        QCOMPARE(s.key({Key::Left, {}}).kind, Outcome::None);
        s.key({Key::Down, {}}); // Kate has no actions
        QCOMPARE(s.key({Key::Right, {}}).kind, Outcome::None);

        // Typing goes back to the best match.
        s.key({Key::Text, "o"});
        s.setArrangement(a);
        QCOMPARE(s.selected()->text, std::string("Konsole"));

        // A click runs the row.
        const Outcome click = s.activate(1, 1);
        QCOMPARE(click.kind, Outcome::Run);
        QCOMPARE(click.result->text, std::string("Key Bindings"));
        QCOMPARE(s.activate(5, 0).kind, Outcome::None);
    }

    // HS-01: several windows with one title (three Konsoles, two Dolphins on
    // one folder) each stay reachable with Up and Down, and new results keep
    // the same one selected, with KRunner's ids and without them.
    void equalResultsStayReachable()
    {
        for (const bool withIds : {true, false}) {
            std::vector<Result> ranked;
            for (int i = 0; i < 3; ++i) {
                Result w = window("Harbor charts", "org.ticktock.Harbormaster", 30, i);
                w.subtext = "Activate running window on Desktop 1";
                if (withIds) {
                    w.id = "windows_0_{" + std::to_string(i) + "}";
                }
                ranked.push_back(w);
            }
            ranked.push_back(app("Harbormaster", "org.ticktock.Harbormaster", 100, 3));
            const Arrangement a = arrange(ranked, "harb");
            SearchSession s;
            s.start("harb");
            s.setArrangement(a);
            QCOMPARE(s.selectedIndex(), 0);
            QCOMPARE(s.key({Key::Down, {}}).kind, Outcome::Moved);
            s.setArrangement(a); // KRunner answers again
            QCOMPARE(s.selectedIndex(), 1);
            s.key({Key::Down, {}});
            s.setArrangement(a);
            QCOMPARE(s.selectedIndex(), 2);
            const Outcome o = s.key({Key::Enter, {}});
            QCOMPARE(o.kind, Outcome::Run);
            QCOMPARE(o.result->sourceRow, 2); // the third window, not the first
            if (withIds) {
                QCOMPARE(o.result->id, std::string("windows_0_{2}"));
                // The windows come back in another order: the same window
                // stays selected, wherever it is now.
                std::vector<Result> turned = {ranked[2], ranked[0], ranked[1], ranked[3]};
                s.setArrangement(arrange(turned, "harb"));
                QCOMPARE(s.selected()->id, std::string("windows_0_{2}"));
            }
        }
    }
};

QTEST_GUILESS_MAIN(SearchTest)
#include "search_test.moc"
