// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The renderer, offscreen: SearchController and SearchOverlay.qml from the
// built QML module. It needs no KRunner runner (the Plasma-free CI job has
// none), so it checks what the overlay adds itself: the shell's own slices,
// the keys, the quick-select hand-off and the drawing of groups.

#include <algorithm>
#include <cmath>
#include <functional>

#include <homemenu.h>
#include <menuformat.h>

#ifdef TICKTOCK_HOMESEARCH_HAS_KSERVICE
#include <KSycoca>
#endif

#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QQmlComponent>
#include <QStandardPaths>
#include <QQmlEngine>
#include <QAccessible>
#include <QClipboard>
#include <QColor>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QInputMethodEvent>
#include <QJSValue>
#include <QAbstractItemModel>
#include <QMap>
#include <QSet>
#include <QHash>
#include <QPointer>
#include <QPointingDevice>
#include <QScopeGuard>
#include <QTimer>

#include <KPluginMetaData>
#include <KRunner/RunnerManager>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QFont>
#include <QFontMetricsF>
#include <QTest>
#include <QThread>
#include <QTouchEvent>

using namespace ticktock::homesearch;
using namespace Qt::StringLiterals;

namespace
{
QStringList announced;
void recordAnnouncements(QAccessibleEvent *event)
{
    if (event->type() == QAccessible::Announcement) {
        announced << static_cast<QAccessibleAnnouncementEvent *>(event)->message();
    }
}
} // namespace

class RendererTest : public QObject
{
    Q_OBJECT

    QQmlEngine m_engine;
    std::unique_ptr<QObject> m_root;
    QObject *m_search = nullptr;

    bool key(int k, const QString &text = QString(), int mods = 0)
    {
        return keyTo(m_search, k, text, mods);
    }
    static bool keyTo(QObject *search, int k, const QString &text = QString(), int mods = 0)
    {
        bool handled = false;
        QMetaObject::invokeMethod(search, "keyPressed", Q_RETURN_ARG(bool, handled), Q_ARG(int, k), Q_ARG(QString, text), Q_ARG(int, mods));
        return handled;
    }

    // An overlay whose KRunner has only the test runner (tests/fakerunner):
    // the system's runners answer nothing, so the rows are known and stay.
    struct Isolated {
        std::unique_ptr<QObject> root;
        QObject *search = nullptr;
        QQuickItem *overlay = nullptr;
        QAbstractItemModel *model = nullptr;
    };
    bool isolated(Isolated &out)
    {
        QQmlComponent c(&m_engine);
        c.setData(R"(
            import QtQuick
            import org.ticktock.homesearch
            Item {
                width: 1280; height: 800
                property alias search: search
                property alias overlay: overlay
                SearchController { id: search }
                SearchOverlay { id: overlay; anchors.fill: parent; controller: search; hubX: 500; hubY: 400; motionScale: 0 }
            })",
                  QUrl());
        out.root.reset(c.create());
        if (!out.root) {
            qWarning("%s", qPrintable(c.errorString()));
            return false;
        }
        out.search = out.root->property("search").value<QObject *>();
        out.overlay = out.root->property("overlay").value<QQuickItem *>();
        out.search->setProperty("shellMenu", m_search->property("shellMenu"));
        out.model = onlyTestRunner(out.search);
        return out.model != nullptr;
    }

    // Every system runner off in the test's own krunnerrc (test mode: under
    // ~/.qttest), before any ResultsModel exists. A ResultsModel builds its
    // default RunnerManager from krunnerrc before onlyTestRunner() can replace
    // it, and that manager loads the D-Bus runners: org.kde.activities2 starts
    // kactivitymanagerd and baloosearch starts baloorunner on the test's bus.
    // With no display there both abort and leave a core dump.
    static void disableSystemRunners()
    {
        QStringList ids;
        for (const KPluginMetaData &runner : KPluginMetaData::findPlugins(u"kf6/krunner"_s)) {
            ids << runner.pluginId();
        }
        // D-Bus runners: their id is X-KDE-PluginInfo-Name, else the file's name.
        const QStringList dirs = QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, u"krunner/dbusplugins"_s, QStandardPaths::LocateDirectory);
        for (const QString &dir : dirs) {
            for (const QFileInfo &info : QDir(dir).entryInfoList({u"*.desktop"_s}, QDir::Files)) {
                ids << info.completeBaseName();
                QFile desktop(info.absoluteFilePath());
                if (desktop.open(QIODevice::ReadOnly | QIODevice::Text)) {
                    for (const QByteArray &line : desktop.readAll().split('\n')) {
                        if (line.startsWith("X-KDE-PluginInfo-Name=")) {
                            ids << QString::fromUtf8(line.mid(22).trimmed());
                        }
                    }
                }
            }
        }
        const QString config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
        QDir().mkpath(config);
        QFile rc(config + u"/krunnerrc"_s);
        QVERIFY(rc.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text));
        rc.write("[Plugins]\n");
        ids.removeDuplicates();
        for (const QString &id : std::as_const(ids)) {
            rc.write((id + u"Enabled=false\n"_s).toUtf8());
        }
    }

    // A controller's KRunner with only the test runner. Every overlay of this
    // test has it, not just the isolated ones: the system's runners would
    // D-Bus-activate services (baloorunner, kactivitymanagerd) on the test's
    // bus, and with no display there they abort and leave a core dump, which
    // starts DrKonqi in the real session.
    static QAbstractItemModel *onlyTestRunner(QObject *search)
    {
        QObject *model = nullptr;
        QMetaObject::invokeMethod(search, "resultsModel", Q_RETURN_ARG(QObject *, model));
        if (!model) {
            return nullptr;
        }
        // A child of the model: it goes with it, whoever deletes it first.
        auto *manager = new KRunner::RunnerManager(model);
        manager->setAllowedRunners({u"ticktock_fakerunner"_s});
        if (!manager->loadRunner(KPluginMetaData(QStringLiteral(FAKE_RUNNER)))) {
            qWarning("the test runner did not load from %s", FAKE_RUNNER);
            return nullptr;
        }
        if (!model->setProperty("runnerManager", QVariant::fromValue(manager))) {
            return nullptr;
        }
        return qobject_cast<QAbstractItemModel *>(model);
    }

public Q_SLOTS: // not private: no test of its own
    void liftNext()
    {
        QMetaObject::invokeMethod(this, [this] { m_lift(); }, Qt::QueuedConnection);
    }

private:
    std::function<void()> m_lift;

#ifdef TICKTOCK_HOMESEARCH_HAS_KSERVICE
    // An app for plain text, in the test's own data folder.
    static void installQuillwort()
    {
        const QString apps = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/applications"_s;
        QVERIFY(QDir().mkpath(apps));
        QFile desktop(apps + u"/org.ticktock.Quillwort.desktop"_s);
        QVERIFY(desktop.open(QIODevice::WriteOnly));
        desktop.write("[Desktop Entry]\nType=Application\nName=Quillwort\nGenericName=Tidemark Editor\nExec=true %F\nMimeType=text/plain;\n");
        desktop.close();
        // KService builds its cache from the XDG menu; a container may have
        // none (a Plasma system always does), so the test brings its own.
        const QString menus = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/menus"_s;
        QVERIFY(QDir().mkpath(menus));
        const QByteArray xdgMenu =
            "<!DOCTYPE Menu PUBLIC \"-//freedesktop//DTD Menu 1.0//EN\" \"http://www.freedesktop.org/standards/menu-spec/menu-1.0.dtd\">\n"
            "<Menu><Name>Applications</Name><DefaultAppDirs/><DefaultDirectoryDirs/><Include><All/></Include></Menu>\n";
        const QStringList names = {QString(qEnvironmentVariable("XDG_MENU_PREFIX") + u"applications.menu"_s), u"applications.menu"_s};
        for (const QString &name : names) {
            QFile m(menus + u'/' + name);
            QVERIFY(m.open(QIODevice::WriteOnly));
            m.write(xdgMenu);
        }
        KSycoca::self()->ensureCacheValid();
    }
#endif

private Q_SLOTS:
    void initTestCase()
    {
        // A test app for plain text in the test's own data folder (Open with).
        QStandardPaths::setTestModeEnabled(true);
        disableSystemRunners();
        m_engine.addImportPath(QStringLiteral(QML_IMPORT_DIR));
        QQmlComponent c(&m_engine);
        c.setData(R"(
            import QtQuick
            import org.ticktock.homesearch
            Item {
                width: 1280; height: 800
                property alias search: search
                property alias overlay: overlay
                property string lastQuickSelect
                SearchController { id: search }
                SearchOverlay {
                    id: overlay
                    anchors.fill: parent
                    controller: search
                    hubX: 500; hubY: 400
                    motionScale: 0
                    onQuickSelect: (c) => lastQuickSelect = c
                }
            })",
                  QUrl());
        m_root.reset(c.create());
        QVERIFY2(m_root, qPrintable(c.errorString()));
        m_search = m_root->property("search").value<QObject *>();
        QVERIFY(m_search);
        QVERIFY(onlyTestRunner(m_search));
        HomeEnvironment env;
        env.settingsModules = {"kcm_kscreen"};
        m_search->setProperty("shellMenu", QString::fromStdString(ticktock::pieengine::writeMenu(homeMenu(env))));
    }

    void searchKeys()
    {
        auto isSearchKey = [this](const QString &text, int mods) {
            bool yes = false;
            QMetaObject::invokeMethod(m_search, "isSearchKey", Q_RETURN_ARG(bool, yes), Q_ARG(QString, text), Q_ARG(int, mods));
            return yes;
        };
        QVERIFY(isSearchKey(QStringLiteral("t"), 0));
        QVERIFY(isSearchKey(QStringLiteral("T"), Qt::ShiftModifier));
        QVERIFY(isSearchKey(QStringLiteral("5"), 0)); // a number starts it too (plate p. 60)
        QVERIFY(!isSearchKey(QStringLiteral("t"), Qt::MetaModifier)); // a quick-select (rule 2.35)
        QVERIFY(!isSearchKey(QStringLiteral("t"), Qt::ControlModifier));
        QVERIFY(!isSearchKey(QStringLiteral(" "), 0));
        // LW-79: a path search keeps its first "/" or "~".
        QVERIFY(isSearchKey(QStringLiteral("/"), 0));
        QVERIFY(isSearchKey(QStringLiteral("~"), Qt::ShiftModifier));
        QVERIFY(!isSearchKey(QStringLiteral("/"), Qt::ControlModifier));
        QVERIFY(!isSearchKey(QString(), 0));
        QString combo;
        QMetaObject::invokeMethod(m_search, "combination", Q_RETURN_ARG(QString, combo), Q_ARG(int, Qt::Key_T), Q_ARG(int, int(Qt::MetaModifier)));
        QCOMPARE(combo, QStringLiteral("Meta+T"));
    }

    // Plate p. 58: typing T finds the Table slice, with Meta+T; Enter on it
    // runs the slice as the pie would.
    void typingFindsTheShellsSlices()
    {
        QSignalSpy slice(m_search, SIGNAL(sliceRequested(QStringList, QString, QVariantMap)));
        QSignalSpy close(m_search, SIGNAL(closeRequested()));
        QSignalSpy chosen(m_search, SIGNAL(chosen()));
        QMetaObject::invokeMethod(m_search, "start", Q_ARG(QString, QStringLiteral("t")), Q_ARG(QString, QString()), Q_ARG(QString, QString()));
        QVERIFY(m_search->property("active").toBool());
        QCOMPARE(m_search->property("query").toString(), QStringLiteral("t"));
        QTRY_COMPARE(m_search->property("bestText").toString(), QStringLiteral("Table"));
        const QVariantList groups = m_search->property("groups").toList();
        QVERIFY(!groups.isEmpty());
        const QVariantMap first = groups.first().toMap();
        QCOMPARE(first.value(QStringLiteral("title")).toString(), QStringLiteral("Home pie"));
        const QVariantMap table = first.value(QStringLiteral("rows")).toList().first().toMap();
        QCOMPARE(table.value(QStringLiteral("shortcut")).toString(), QStringLiteral("Meta+T"));
        QVERIFY(table.value(QStringLiteral("best")).toBool());

        // The overlay is up and draws the rows.
        auto *overlay = m_root->property("overlay").value<QQuickItem *>();
        QVERIFY(overlay->isVisible());

        QVERIFY(key(Qt::Key_Return));
        QCOMPARE(slice.size(), 1);
        QCOMPARE(slice.first().at(0).toStringList(), QStringList{QStringLiteral("table")});
        QCOMPARE(slice.first().at(1).toString(), QString::fromLatin1(actions::ShowTable));
        QCOMPARE(close.size(), 1);
        QCOMPARE(chosen.size(), 1); // the select chime, as for a slice
        QVERIFY(!m_search->property("active").toBool());
    }

    // Phase 7.1: the field, the list, the sections and the rows have roles and
    // names for AT-SPI, and the decorative tiles are ignored.
    void accessibleRolesAndNames()
    {
        QAccessible::setActive(true);
        QQuickWindow window;
        window.resize(1280, 800);
        auto *rootItem = qobject_cast<QQuickItem *>(m_root.get());
        QVERIFY(rootItem);
        rootItem->setParentItem(window.contentItem());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QMetaObject::invokeMethod(m_search, "start", Q_ARG(QString, QStringLiteral("t")), Q_ARG(QString, QString()), Q_ARG(QString, QString()));
        QTRY_COMPARE(m_search->property("bestText").toString(), QStringLiteral("Table"));
        auto *overlay = m_root->property("overlay").value<QQuickItem *>();
        QTest::qWait(100);

        QAccessibleInterface *top = QAccessible::queryAccessibleInterface(overlay);
        QVERIFY(top);
        QCOMPARE(top->text(QAccessible::Name), QStringLiteral("Search"));
        QMap<QAccessible::Role, QStringList> seen;
        auto walk = [&](auto &&self, QAccessibleInterface *i) -> void {
            if (!i || i->state().invisible) {
                return;
            }
            seen[i->role()] << i->text(QAccessible::Name);
            for (int c = 0; c < i->childCount(); ++c) {
                self(self, i->child(c));
            }
        };
        walk(walk, top);
        QVERIFY2(seen[QAccessible::EditableText].contains(QStringLiteral("Search")), "the field has no role and name");
        QVERIFY2(seen[QAccessible::List].contains(QStringLiteral("Results")), "the list has no role and name");
        QVERIFY2(seen[QAccessible::Grouping].contains(QStringLiteral("Home pie")), "the section has no role and name");
        QVERIFY2(seen[QAccessible::ListItem].contains(QStringLiteral("Table")), "the row has no role and name");
        QVERIFY2(seen[QAccessible::Button].contains(QStringLiteral("Back to the pie")), "the hub button has no role and name");
        // HS-04: the field keeps the focus, so a move of the selection is
        // announced: the row's name and its place.
        announced.clear();
        const QAccessible::UpdateHandler previous = QAccessible::installUpdateHandler(recordAnnouncements);
        QMetaObject::invokeMethod(m_search, "reset");
        QMetaObject::invokeMethod(m_search, "start", Q_ARG(QString, QStringLiteral("s")), Q_ARG(QString, QString()), Q_ARG(QString, QString()));
        QTRY_VERIFY(m_search->property("resultCount").toInt() >= 2);
        QVERIFY(key(Qt::Key_Down));
        QVERIFY(m_search->property("selectedIndex").toInt() >= 1);
        // KRunner's runners may still answer and move the row: what is
        // announced is the selection as it is now.
        auto selectedNow = [this] {
            const QVariantList groups = m_search->property("groups").toList();
            const QVariantMap row = groups.at(m_search->property("selectedGroup").toInt()).toMap().value(u"rows"_s).toList().at(m_search->property("selectedRow").toInt()).toMap();
            return std::make_pair(row.value(u"text"_s).toString(), m_search->property("selectedIndex").toInt() + 1);
        };
        QTRY_VERIFY(std::any_of(announced.cbegin(), announced.cend(), [&](const QString &a) {
            const auto [text, place] = selectedNow();
            return a.startsWith(text) && a.contains(u", %1 of "_s.arg(place));
        }));
        QAccessible::installUpdateHandler(previous);
        rootItem->setParentItem(nullptr);
        QMetaObject::invokeMethod(m_search, "reset");
    }

    // Phase 7.1 (HS-04): the target's chip and a result's action buttons have
    // roles and names too, and an action button can be pressed through them.
    void accessibleChipAndActions()
    {
        QAccessible::setActive(true);
        Isolated t;
        QVERIFY(isolated(t));
        QQuickWindow window;
        window.resize(1280, 800);
        auto *rootItem = qobject_cast<QQuickItem *>(t.root.get());
        QVERIFY(rootItem);
        rootItem->setParentItem(window.contentItem());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto named = [&](QAccessible::Role role) {
            QStringList out;
            auto walk = [&](auto &&self, QAccessibleInterface *i) -> void {
                if (!i || i->state().invisible) {
                    return;
                }
                if (i->role() == role) {
                    out << i->text(QAccessible::Name);
                }
                for (int c = 0; c < i->childCount(); ++c) {
                    self(self, i->child(c));
                }
            };
            walk(walk, QAccessible::queryAccessibleInterface(t.overlay));
            return out;
        };

        QMetaObject::invokeMethod(t.search, "start", Q_ARG(QString, u"qqactions"_s), Q_ARG(QString, u"tide-tables.pdf"_s), Q_ARG(QString, QString()),
                                  Q_ARG(QStringList, QStringList()));
        QTRY_COMPARE(t.search->property("bestText").toString(), u"qqtest actions"_s);
        QTRY_VERIFY2(named(QAccessible::StaticText).contains(u"Searching in tide-tables.pdf"_s), "the chip has no role and name");

        QVERIFY(keyTo(t.search, Qt::Key_Right));
        QVERIFY(t.search->property("actionsShown").toBool());
        QTRY_VERIFY2(named(QAccessible::Button).contains(u"Open"_s), "the Open button has no role and name");
        QTRY_VERIFY2(named(QAccessible::Button).contains(u"Copy"_s), "the action button has no role and name");
        rootItem->setParentItem(nullptr);
    }

    // HS-03 and LW-26: Up and Down move the selection without building any
    // row again, and only the selected row is lit (the best match until the
    // selection moves).
    void selectionMovesWithoutNewRows()
    {
        Isolated t;
        QVERIFY(isolated(t));
        QMetaObject::invokeMethod(t.search, "start", Q_ARG(QString, u"s"_s), Q_ARG(QString, QString()), Q_ARG(QString, QString()),
                                  Q_ARG(QStringList, QStringList()));
        QTRY_VERIFY(t.search->property("resultCount").toInt() >= 3);
        QTest::qWait(300); // the shell's slices and any late answer
        // Delegates hang in the item tree (their QObject parent is not the overlay).
        auto rows = [&] {
            QList<QQuickItem *> out;
            auto walk = [&](auto &&self, QQuickItem *item) -> void {
                if (item->objectName() == u"resultRow"_s) {
                    out << item;
                }
                for (QQuickItem *child : item->childItems()) {
                    self(self, child);
                }
            };
            walk(walk, t.overlay);
            return out;
        };
        auto lit = [&] {
            QList<QQuickItem *> out;
            for (QQuickItem *i : rows()) {
                if (i->property("color").value<QColor>().alphaF() > 0) {
                    out << i;
                }
            }
            return out;
        };
        const QList<QQuickItem *> before = rows();
        QVERIFY(before.size() >= 3);
        QList<QPointer<QQuickItem>> kept;
        for (QQuickItem *i : before) {
            kept << i;
        }
        QTRY_COMPARE(lit().size(), 1);
        QVERIFY(lit().first()->property("selected").toBool());
        QCOMPARE(t.search->property("selectedIndex").toInt(), 0);
        for (int n = 1; n <= 2; ++n) {
            QVERIFY(keyTo(t.search, Qt::Key_Down));
            QCOMPARE(t.search->property("selectedIndex").toInt(), n);
            QCOMPARE(lit().size(), 1); // LW-26: one lit row, the selected one
            QVERIFY(lit().first()->property("selected").toBool());
        }
        QVERIFY(keyTo(t.search, Qt::Key_Up));
        QCOMPARE(t.search->property("selectedIndex").toInt(), 1);
        for (const QPointer<QQuickItem> &i : kept) {
            QVERIFY2(i, "a row was built again for a move of the selection");
        }
        QCOMPARE(rows().size(), before.size());
    }

    // HS-02: KRunner's rows move while the list shown is still the earlier
    // one (it follows 20 ms later): Enter runs the result shown as selected,
    // never whatever is at its old row now.
    void enterRunsTheShownResultWhileKRunnerAnswers()
    {
        Isolated t;
        QVERIFY(isolated(t));
        qApp->setProperty("fakeRunnerRan", QVariant());
        QSignalSpy ran(t.search, SIGNAL(ran(QString, QString)));
        bool pressed = false;
        QString modelTopAtEnter;
        QString shownAtEnter;
        auto onModelChange = [&] {
            if (pressed || t.model->rowCount() < 2) {
                return;
            }
            pressed = true;
            // After the controller has only scheduled its rebuild.
            QTimer::singleShot(0, t.search, [&] {
                modelTopAtEnter = t.model->index(0, 0).data().toString();
                shownAtEnter = t.search->property("bestText").toString();
                keyTo(t.search, Qt::Key_Return);
            });
        };
        connect(t.model, &QAbstractItemModel::rowsInserted, this, onModelChange);
        connect(t.model, &QAbstractItemModel::layoutChanged, this, onModelChange);
        connect(t.model, &QAbstractItemModel::modelReset, this, onModelChange);
        QMetaObject::invokeMethod(t.search, "start", Q_ARG(QString, u"qqtest"_s), Q_ARG(QString, QString()), Q_ARG(QString, QString()),
                                  Q_ARG(QStringList, QStringList()));
        QTRY_COMPARE(t.search->property("bestText").toString(), u"qqtest alpha"_s);
        // HS-20: a result with no icon the theme knows shows its source's generic one.
        QCOMPARE(t.search->property("groups").toList().first().toMap().value(u"rows"_s).toList().first().toMap().value(u"icon"_s).toString(),
                 u"system-run"_s);
        QTRY_VERIFY_WITH_TIMEOUT(pressed, 5000);
        QTRY_COMPARE(ran.size(), 1);
        // The race really happened: zulu had taken the model's first row.
        QCOMPARE(modelTopAtEnter, u"qqtest zulu"_s);
        QCOMPARE(shownAtEnter, u"qqtest alpha"_s);
        QCOMPARE(qApp->property("fakeRunnerRan").toString(), u"qqtest alpha"_s);
        QCOMPARE(ran.first().at(1).toString(), u"qqtest alpha"_s);
        t.root.reset();
    }

    // LW-64: a match with no title is no row (an "Open windows" group with
    // an empty row).
    void untitledMatchesAreNoRows()
    {
        Isolated t;
        QVERIFY(isolated(t));
        QMetaObject::invokeMethod(t.search, "start", Q_ARG(QString, u"qqempty"_s), Q_ARG(QString, QString()), Q_ARG(QString, QString()),
                                  Q_ARG(QStringList, QStringList()));
        QTRY_COMPARE(t.search->property("bestText").toString(), u"qqtest named"_s);
        QTest::qWait(200);
        for (const QVariant &g : t.search->property("groups").toList()) {
            for (const QVariant &row : g.toMap().value(u"rows"_s).toList()) {
                QVERIFY2(!row.toMap().value(u"text"_s).toString().isEmpty(), "a row with no title");
            }
        }
        t.root.reset();
    }

    // HS-12: the web row for a query with no address keeps the overlay open
    // (it closed on nothing).
    void webRowWithNoAddressKeepsTheOverlay()
    {
        Isolated t;
        QVERIFY(isolated(t));
        qputenv("TICKTOCK_HOMESEARCH_TEST_NO_WEB_ADDRESS", "1");
        QSignalSpy close(t.search, SIGNAL(closeRequested()));
        QSignalSpy chosen(t.search, SIGNAL(chosen()));
        QMetaObject::invokeMethod(t.search, "start", Q_ARG(QString, u"qqtest"_s), Q_ARG(QString, QString()), Q_ARG(QString, QString()),
                                  Q_ARG(QStringList, QStringList()));
        QTRY_COMPARE(t.search->property("bestText").toString(), u"qqtest alpha"_s);
        const QVariantList groups = t.search->property("groups").toList();
        if (groups.last().toMap().value(u"title"_s).toString() != u"Web"_s) {
            qunsetenv("TICKTOCK_HOMESEARCH_TEST_NO_WEB_ADDRESS");
            QSKIP("no default search engine here: no web row");
        }
        // Down to the last row, the web, and Enter.
        while (keyTo(t.search, Qt::Key_Down) && t.search->property("selectedIndex").toInt() < t.search->property("resultCount").toInt() - 1) {
        }
        QCOMPARE(t.search->property("selectedIndex").toInt(), t.search->property("resultCount").toInt() - 1);
        keyTo(t.search, Qt::Key_Return);
        QVERIFY(t.search->property("active").toBool());
        QCOMPARE(close.size(), 0);
        QCOMPARE(chosen.size(), 0); // nothing ran: no chime
        qunsetenv("TICKTOCK_HOMESEARCH_TEST_NO_WEB_ADDRESS");
        t.root.reset();
    }

    void backspaceAndEscBringBackThePie()
    {
        QSignalSpy restore(m_search, SIGNAL(restoreRequested()));
        QMetaObject::invokeMethod(m_search, "start", Q_ARG(QString, QStringLiteral("p")), Q_ARG(QString, QString()), Q_ARG(QString, QString()));
        QVERIFY(key(Qt::Key_O, QStringLiteral("o")));
        QCOMPARE(m_search->property("query").toString(), QStringLiteral("po"));
        QVERIFY(key(Qt::Key_Backspace));
        QVERIFY(key(Qt::Key_Backspace));
        QVERIFY(m_search->property("active").toBool());
        QCOMPARE(restore.size(), 0);
        QVERIFY(key(Qt::Key_Backspace));
        QCOMPARE(restore.size(), 1);
        QVERIFY(!m_search->property("active").toBool());

        QMetaObject::invokeMethod(m_search, "start", Q_ARG(QString, QStringLiteral("p")), Q_ARG(QString, QString()), Q_ARG(QString, QString()));
        QVERIFY(key(Qt::Key_Escape));
        QCOMPARE(restore.size(), 2);

        QMetaObject::invokeMethod(m_search, "start", Q_ARG(QString, QStringLiteral("p")), Q_ARG(QString, QString()), Q_ARG(QString, QString()));
        QMetaObject::invokeMethod(m_search, "restore"); // the field's hub button
        QCOMPARE(restore.size(), 3);
    }

    // Combinations with Ctrl, Alt or Meta are not the field's: the overlay
    // hands them on as quick-selects (rule 2.44).
    void quickSelectsGoToThePie()
    {
        QMetaObject::invokeMethod(m_search, "start", Q_ARG(QString, QStringLiteral("x")), Q_ARG(QString, QString()), Q_ARG(QString, QString()));
        QVERIFY(!key(Qt::Key_T, QStringLiteral("t"), Qt::MetaModifier));
        auto *overlay = m_root->property("overlay").value<QQuickItem *>();
        QKeyEvent e(QEvent::KeyPress, Qt::Key_T, Qt::MetaModifier, QStringLiteral("t"));
        QCoreApplication::sendEvent(overlay, &e);
        QCOMPARE(m_root->property("lastQuickSelect").toString(), QStringLiteral("Meta+T"));
        QCOMPARE(m_search->property("query").toString(), QStringLiteral("x"));
        QMetaObject::invokeMethod(m_search, "reset");
    }

    // HS-17 (the maintainer's decision): Ctrl+V pastes (one line),
    // Ctrl+Backspace deletes a word, Ctrl+A selects all; other Ctrl
    // combinations stay quick-selects.
    void ctrlEditsTheField()
    {
        QMetaObject::invokeMethod(m_search, "start", Q_ARG(QString, u"h"_s), Q_ARG(QString, QString()), Q_ARG(QString, QString()));
        QTRY_COMPARE(m_root->property("overlay").value<QQuickItem *>()->property("morph").toReal(), 1.0);
        QGuiApplication::clipboard()->setText(u"arbor\ncharts"_s);
        QVERIFY(key(Qt::Key_V, u"\x16"_s, Qt::ControlModifier));
        QCOMPARE(m_search->property("query").toString(), u"harbor charts"_s);
        QVERIFY(key(Qt::Key_Backspace, QString(), Qt::ControlModifier));
        QCOMPARE(m_search->property("query").toString(), u"harbor "_s);
        QVERIFY(key(Qt::Key_A, u"\x01"_s, Qt::ControlModifier));
        QVERIFY(m_search->property("allSelected").toBool());
        auto *overlay = m_root->property("overlay").value<QQuickItem *>();
        QQuickItem *selection = nullptr;
        auto walk = [&](auto &&self, QQuickItem *item) -> void {
            if (item->objectName() == u"querySelection"_s) {
                selection = item;
            }
            for (QQuickItem *child : item->childItems()) {
                self(self, child);
            }
        };
        walk(walk, overlay);
        QVERIFY(selection); // drawn while allSelected (its visible binding); effective visibility is not reliable offscreen here
        QVERIFY(key(Qt::Key_T, u"t"_s));
        QCOMPARE(m_search->property("query").toString(), u"t"_s);
        QVERIFY(!m_search->property("allSelected").toBool());
        QVERIFY(!key(Qt::Key_T, u"\x14"_s, Qt::ControlModifier)); // still a quick-select
        QVERIFY(!key(Qt::Key_V, u"v"_s, Qt::AltModifier));
        QVERIFY(m_search->property("active").toBool());
        QMetaObject::invokeMethod(m_search, "reset");
    }

    // A context pie's target: its own actions first, the chip, and Backspace
    // past the first letter removes the chip (rule 2.48, plate p. 61).
    void targetChip()
    {
        const char *file = R"({"format":"org.ticktock.menu","version":1,"menu":{"id":"file","label":"tide-tables.pdf","items":[
            {"id":"open","label":"Open","action":{"type":"file.open","args":{}}},
            {"id":"share","label":"Share","action":{"type":"file.share","args":{}}}]}})";
        QMetaObject::invokeMethod(m_search, "start", Q_ARG(QString, QStringLiteral("s")), Q_ARG(QString, QStringLiteral("tide-tables.pdf")),
                                  Q_ARG(QString, QString::fromLatin1(file)));
        QCOMPARE(m_search->property("chip").toString(), QStringLiteral("tide-tables.pdf"));
        QTRY_COMPARE(m_search->property("bestText").toString(), QStringLiteral("Share"));
        bool isApp = true;
        QMetaObject::invokeMethod(m_search, "requestAppContext", Q_RETURN_ARG(bool, isApp), Q_ARG(int, 0), Q_ARG(int, 0), Q_ARG(qreal, 1.0),
                                  Q_ARG(qreal, 1.0));
        QVERIFY(!isApp); // a target's action is no app
        QCOMPARE(m_search->property("groups").toList().first().toMap().value(QStringLiteral("title")).toString(), QStringLiteral("tide-tables.pdf"));
        key(Qt::Key_Backspace);
        QCOMPARE(m_search->property("chip").toString(), QStringLiteral("tide-tables.pdf"));
        key(Qt::Key_Backspace);
        QCOMPARE(m_search->property("chip").toString(), QString());
        QVERIFY(m_search->property("active").toBool());
        key(Qt::Key_S, QStringLiteral("s"));
        QTRY_VERIFY(m_search->property("bestText").toString() != QStringLiteral("Share")); // the whole system now
        QMetaObject::invokeMethod(m_search, "reset");
    }

    // Typed into a context pie over a file: the apps that open it, after
    // its own actions, as "Open with"; Enter asks the host to open the file
    // with the chosen app (rule 2.48; the integration session's call of
    // 2026-12-01).
    void openWith()
    {
#ifndef TICKTOCK_HOMESEARCH_HAS_KSERVICE
        QSKIP("built without KService: no Open with group");
#else
        installQuillwort();
        if (QTest::currentTestFailed()) {
            return;
        }

        const QString file = QDir::temp().filePath(u"tide-notes.txt"_s);
        QFile f(file);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("high water 06:12\n");
        f.close();
        const QString url = QUrl::fromLocalFile(file).toString();
        const char *menu = R"({"format":"org.ticktock.menu","version":1,"menu":{"id":"file","label":"tide-notes.txt","items":[
            {"id":"share","label":"Share","action":{"type":"file.share","args":{}}}]}})";
        QSignalSpy spy(m_search, SIGNAL(openWithRequested(QString, QStringList)));
        QMetaObject::invokeMethod(m_search, "start", Q_ARG(QString, u"q"_s), Q_ARG(QString, u"tide-notes.txt"_s),
                                  Q_ARG(QString, QString::fromLatin1(menu)), Q_ARG(QStringList, QStringList{url}));
        QTRY_COMPARE(m_search->property("bestText").toString(), u"Quillwort"_s);
        QCOMPARE(m_search->property("groups").toList().first().toMap().value(u"title"_s).toString(), u"Open with"_s);
        // The generic name finds it too.
        key(Qt::Key_Backspace);
        for (const QChar c : u"tidem"_s) {
            key(Qt::Key(c.toUpper().unicode()), QString(c));
        }
        QTRY_COMPARE(m_search->property("bestText").toString(), u"Quillwort"_s);
        // The context trigger on its row asks for its app-icon pie there; on
        // the target's own action, nothing.
        QSignalSpy appSpy(m_search, SIGNAL(appContextRequested(QString, qreal, qreal)));
        bool isApp = false;
        QMetaObject::invokeMethod(m_search, "requestAppContext", Q_RETURN_ARG(bool, isApp), Q_ARG(int, 0), Q_ARG(int, 0), Q_ARG(qreal, 12.0),
                                  Q_ARG(qreal, 34.0));
        QVERIFY(isApp);
        QCOMPARE(appSpy.size(), 1);
        QCOMPARE(appSpy.first().at(0).toString(), u"org.ticktock.Quillwort"_s);
        QCOMPARE(appSpy.first().at(1).toReal(), 12.0);
        QMetaObject::invokeMethod(m_search, "requestSelectedAppContext", Q_RETURN_ARG(bool, isApp), Q_ARG(qreal, 5.0), Q_ARG(qreal, 6.0));
        QVERIFY(isApp);
        QCOMPARE(appSpy.size(), 2);
        QVERIFY(m_search->property("active").toBool()); // the overlay stays until the app pie opens
        key(Qt::Key_Return);
        QCOMPARE(spy.size(), 1);
        QCOMPARE(spy.first().at(0).toString(), u"org.ticktock.Quillwort"_s);
        QCOMPARE(spy.first().at(1).toStringList(), QStringList{url});
        QVERIFY(!m_search->property("active").toBool());

        // Without the chip (no target), no Open with group.
        QMetaObject::invokeMethod(m_search, "start", Q_ARG(QString, u"q"_s), Q_ARG(QString, QString()), Q_ARG(QString, QString()),
                                  Q_ARG(QStringList, QStringList{url}));
        QTest::qWait(100);
        QVERIFY(m_search->property("bestText").toString() != u"Quillwort"_s);
        QMetaObject::invokeMethod(m_search, "reset");
        QFile::remove(file);
#endif
    }

    // The shared press and hold on a result (the gesture vocabulary: 500 ms
    // within 12 px), by a finger and by the mouse: the app's pie, where the
    // press went down, and the result is not run as well. A press that is
    // shorter runs it; one that moved, lost its touch or got a second finger
    // opens no pie, and the last two run nothing either. The events' own times
    // decide, whatever a busy computer does to the timer.
    void pressAndHold_data()
    {
        QTest::addColumn<bool>("finger");
        QTest::newRow("finger") << true;
        QTest::newRow("mouse") << false;
    }
    void pressAndHold()
    {
#ifndef TICKTOCK_HOMESEARCH_HAS_KSERVICE
        QSKIP("built without KService: no app to hold");
#else
        QFETCH(bool, finger);
        installQuillwort();
        if (QTest::currentTestFailed()) {
            return;
        }
        Isolated o;
        QVERIFY(isolated(o));
        auto *rootItem = qobject_cast<QQuickItem *>(o.root.get());
        QQuickWindow window;
        window.resize(1280, 800);
        rootItem->setParentItem(window.contentItem());
        const auto detach = qScopeGuard([&] { rootItem->setParentItem(nullptr); });
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        const QString file = QDir::temp().filePath(u"tide-notes-hold.txt"_s);
        QFile f(file);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("high water 06:12\n");
        f.close();
        const auto remove = qScopeGuard([&] { QFile::remove(file); });
        QSignalSpy ran(o.search, SIGNAL(openWithRequested(QString, QStringList)));
        QSignalSpy pies(o.search, SIGNAL(appContextRequested(QString, qreal, qreal)));
        QQuickItem *area = nullptr;
        // The search for the app, and its row's mouse area.
        const auto start = [&] {
            QMetaObject::invokeMethod(o.search, "reset");
            const char *menu = R"({"format":"org.ticktock.menu","version":1,"menu":{"id":"file","label":"tide-notes.txt","items":[
                {"id":"share","label":"Share","action":{"type":"file.share","args":{}}}]}})";
            QMetaObject::invokeMethod(o.search, "start", Q_ARG(QString, u"q"_s), Q_ARG(QString, u"tide-notes.txt"_s), Q_ARG(QString, QString::fromLatin1(menu)),
                                      Q_ARG(QStringList, QStringList{QUrl::fromLocalFile(file).toString()}));
            const auto find = [&] {
                area = nullptr;
                QList<QQuickItem *> todo{o.overlay->findChild<QQuickItem *>(u"results"_s)};
                while (!todo.isEmpty() && !area) {
                    QQuickItem *item = todo.takeFirst();
                    if (!item || !item->isVisible()) {
                        continue;
                    }
                    if (item->objectName() == u"resultRow"_s) {
                        for (QQuickItem *child : item->childItems()) {
                            if (child->property("pressAndHoldInterval").isValid()) {
                                area = child;
                            }
                        }
                    }
                    todo << item->childItems();
                }
                return area != nullptr;
            };
            const bool found = QTest::qWaitFor([&] { return o.search->property("bestText").toString() == u"Quillwort"_s && find(); });
            QTest::qWait(50); // the rows are laid out
            ran.clear();
            pies.clear();
            return found && find();
        };
        static QPointingDevice *touch = QTest::createTouchDevice();
        const auto at = [&] { return area->mapToScene(QPointF(area->width() / 2, area->height() / 2)).toPoint(); };
        const auto press = [&](QPoint p) {
            finger ? void(QTest::touchEvent(&window, touch).press(0, p)) : QTest::mousePress(&window, Qt::LeftButton, {}, p);
        };
        const auto move = [&](QPoint p) {
            finger ? void(QTest::touchEvent(&window, touch).move(0, p)) : QTest::mouseMove(&window, p);
        };
        const auto lift = [&](QPoint p) {
            finger ? void(QTest::touchEvent(&window, touch).release(0, p)) : QTest::mouseRelease(&window, Qt::LeftButton, {}, p);
        };

        // Held, not quite still: 500 ms.
        QVERIFY(start());
        QCOMPARE(area->property("pressAndHoldInterval").toInt(), 500);
        QPoint p = at();
        QElapsedTimer since;
        since.start();
        press(p);
        move(p + QPoint(5, 2));
        QVERIFY(pies.isEmpty());
        QTRY_COMPARE(pies.size(), 1);
        QVERIFY2(since.elapsed() >= 450, qPrintable(QString::number(since.elapsed())));
        QCOMPARE(pies[0][0].toString(), u"org.ticktock.Quillwort"_s);
        QCOMPARE(QPointF(pies[0][1].toReal(), pies[0][2].toReal()).toPoint(), p);
        lift(p + QPoint(5, 2));
        QTest::qWait(50);
        QCOMPARE(pies.size(), 1);
        QCOMPARE(ran.size(), 0); // not a tap too

        // Shorter: the result runs.
        QVERIFY(start());
        p = at();
        press(p);
        QTest::qWait(100);
        lift(p);
        QCOMPARE(ran.size(), 1);
        QCOMPARE(pies.size(), 0);

        // Moved along the row: no hold.
        QVERIFY(start());
        p = at();
        press(p);
        move(p + QPoint(14, 0));
        QTest::qWait(900);
        QCOMPARE(pies.size(), 0);
        lift(p + QPoint(14, 0));
        QCOMPARE(pies.size(), 0);

        if (finger) {
            // A second finger, anywhere on the search, soon or late.
            for (const QPoint &other : {p + QPoint(0, 30), QPoint(40, 40)}) {
                for (const int ms : {20, 900}) {
                    QVERIFY(start());
                    p = at();
                    press(p);
                    QTest::qWait(20);
                    QTest::touchEvent(&window, touch).stationary(0).press(1, other);
                    QTest::qWait(ms);
                    QTest::touchEvent(&window, touch).stationary(0).release(1, other);
                    lift(p);
                    QTest::qWait(20);
                    QCOMPARE(pies.size(), 0);
                    QCOMPARE(ran.size(), 0);
                }
            }
            // The compositor took the finger.
            QVERIFY(start());
            press(at());
            QTest::qWait(20);
            QTouchEvent cancel(QEvent::TouchCancel, touch);
            QCoreApplication::sendEvent(&window, &cancel);
            QTest::qWait(900);
            QCOMPARE(pies.size(), 0);
            QCOMPARE(ran.size(), 0);
            // Held, but the lift comes before the timer does.
            QVERIFY(start());
            p = at();
            press(p);
            QThread::msleep(700);
            lift(p);
            QCOMPARE(pies.size(), 1);
            QCOMPARE(ran.size(), 0);
        } else {
            // A busy computer: a quick click's release is waiting behind the
            // timer (QTest's mouse events are 1 ms apart by their own times).
            QVERIFY(start());
            m_lift = [&] { lift(at()); };
            connect(area, SIGNAL(pressAndHold(QQuickMouseEvent *)), this, SLOT(liftNext()));
            press(at());
            QThread::msleep(700);
            QTRY_COMPARE(ran.size(), 1);
            QCOMPARE(pies.size(), 0);
        }
        QMetaObject::invokeMethod(o.search, "reset");
#endif
    }

    // The first key morphs the pie into the panel (120 ms authored) and the
    // best match is aimed 60 ms after that starts (motion study, "Typing
    // searches"); both are times the effects speed (here 1).
    void morphAndPreAim()
    {
        auto *overlay = m_root->property("overlay").value<QQuickItem *>();
        QMetaObject::invokeMethod(m_search, "reset");
        QTRY_COMPARE(overlay->property("morph").toReal(), 0.0);
        QMetaObject::invokeMethod(m_search, "start", Q_ARG(QString, QStringLiteral("t")), Q_ARG(QString, QString()), Q_ARG(QString, QString()),
                                  Q_ARG(QStringList, QStringList()));
        QCOMPARE(overlay->property("aim").toReal(), 0.0);
        // The slice that matches ("Table") has a row to fly to: its place in
        // the final layout, inside the panel.
        QTRY_VERIFY(overlay->property("flyTargets").toMap().contains(QStringLiteral("table")));
        const QVariantMap target = overlay->property("flyTargets").toMap().value(QStringLiteral("table")).toMap();
        auto *panel = overlay->findChild<QQuickItem *>(QStringLiteral("panel"));
        QVERIFY(target.value(QStringLiteral("ix")).toReal() > panel->x());
        QVERIFY(target.value(QStringLiteral("ix")).toReal() < panel->x() + panel->width());
        QVERIFY(target.value(QStringLiteral("iy")).toReal() > panel->y());
        QVERIFY(target.value(QStringLiteral("iy")).toReal() < panel->y() + panel->height());
        QTRY_COMPARE(overlay->property("morph").toReal(), 1.0);
        QTRY_COMPARE(overlay->property("aim").toReal(), 1.0);
        QMetaObject::invokeMethod(m_search, "reset");
        QTRY_COMPARE(overlay->property("morph").toReal(), 0.0);
        // Kept, so that the rows fly back on Backspace; a new session starts clean.
        QVERIFY(overlay->property("flyTargets").toMap().contains(QStringLiteral("table")));
    }

    // The copies of the pie's slices that fly to the search: kept from one
    // ring to the next and told what to show, not made anew with each step of
    // the pie's aim; all there when a search starts; none for a reel, whose
    // level has every app (its 233 copies made it open 0.4 s late).
    void flyingCopiesAreKept()
    {
        auto *overlay = m_root->property("overlay").value<QQuickItem *>();
        QMetaObject::invokeMethod(m_search, "reset");
        // In a window, as an item in none is never visible.
        QQuickWindow window;
        auto *rootItem = qobject_cast<QQuickItem *>(m_root.get());
        QVERIFY(rootItem);
        rootItem->setParentItem(window.contentItem());
        // With the motion on, and slow enough (4 s) to look into however long
        // KRunner's start holds this thread; as it was after.
        const QVariant speed = overlay->property("motionScale");
        overlay->setProperty("motionScale", 25.0);
        const auto restore = qScopeGuard([this, overlay, speed, rootItem] {
            rootItem->setParentItem(nullptr);
            QMetaObject::invokeMethod(m_search, "reset");
            overlay->setProperty("pieLevel", QVariant());
            overlay->setProperty("motionScale", speed);
        });
        const auto copies = [overlay] {
            QList<QQuickItem *> out;
            for (QQuickItem *item : overlay->childItems()) {
                if (item->objectName() == u"flyingSlice"_s) {
                    out << item;
                }
            }
            return out;
        };
        // What each copy shows, in order; "-" for one that would not be seen.
        const auto shown = [&copies, overlay] {
            QStringList out;
            const qsizetype wanted = overlay->property("flySlices").value<QJSValue>().toVariant().toList().size();
            for (QQuickItem *copy : copies()) {
                QVariant slice = copy->property("modelData");
                if (slice.canConvert<QJSValue>()) {
                    slice = slice.value<QJSValue>().toVariant();
                }
                out << (copy->property("index").toInt() < wanted ? slice.toMap().value(u"id"_s).toString() : u"-"_s);
            }
            return out;
        };
        const auto level = [](int form, int slices, const QString &name, int aimed = -1) {
            QVariantList list;
            for (int i = 0; i < slices; ++i) {
                list << QVariantMap{{u"id"_s, QString(name + QString::number(i))}, {u"label"_s, u"Slice %1"_s.arg(i)}, {u"icon"_s, u"view-grid"_s}, {u"iconX"_s, 500},
                                    {u"iconY"_s, 300}, {u"iconSize"_s, 40}, {u"aimed"_s, i == aimed}};
            }
            return QVariantMap{{u"radius"_s, 200.0}, {u"spanStart"_s, 0.0}, {u"span"_s, 360.0}, {u"form"_s, form}, {u"slices"_s, list}};
        };
        const auto start = [this] {
            QMetaObject::invokeMethod(m_search, "start", Q_ARG(QString, u"t"_s), Q_ARG(QString, QString()), Q_ARG(QString, QString()));
        };
        QTRY_COMPARE(overlay->property("morph").toReal(), 0.0);

        // A ring opens: nothing is made then, and all of it soon after.
        const qsizetype before = copies().size();
        overlay->setProperty("pieLevel", level(0, 8, u"a"_s));
        QCOMPARE(copies().size(), before);
        QTRY_COMPARE(shown(), (QStringList{u"a0"_s, u"a1"_s, u"a2"_s, u"a3"_s, u"a4"_s, u"a5"_s, u"a6"_s, u"a7"_s}));
        const QList<QQuickItem *> made = copies();
        // The aim moves: the same copies.
        for (int aimed = 0; aimed < 8; ++aimed) {
            overlay->setProperty("pieLevel", level(0, 8, u"a"_s, aimed));
        }
        QCOMPARE(copies(), made);
        // Another ring, and a letter at once: its slices, on the same copies,
        // before the morph's first frame.
        overlay->setProperty("pieLevel", level(0, 3, u"b"_s));
        start();
        QCOMPARE(overlay->property("morph").toReal(), 0.0);
        QCOMPARE(shown(), (QStringList{u"b0"_s, u"b1"_s, u"b2"_s, u"-"_s, u"-"_s, u"-"_s, u"-"_s, u"-"_s}));
        QCOMPARE(copies(), made);
        QTRY_VERIFY(made.at(0)->isVisible());
        QVERIFY(!made.at(3)->isVisible());
        QMetaObject::invokeMethod(m_search, "reset"); // back, mid-flight
        QCOMPARE(copies(), made);
        QVERIFY(made.at(0)->isVisible());
        QTRY_COMPARE_WITH_TIMEOUT(overlay->property("morph").toReal(), 0.0, 10000);
        QVERIFY(!made.at(0)->isVisible());
        overlay->setProperty("motionScale", 0.0); // the rest cuts
        // A list, a reel and a control (PieController's forms): the pie draws
        // no slices for them, so no copies, at rest or for a search.
        for (const int form : {3, 4, 5}) {
            overlay->setProperty("pieLevel", level(form, 40, u"r"_s));
            QTest::qWait(350); // past the rest the copies are made after
            QCOMPARE(copies(), made);
            start();
            QCOMPARE(copies(), made);
            QTRY_COMPARE(overlay->property("morph").toReal(), 1.0);
            QVERIFY(!shown().contains(u"r0"_s));
            QMetaObject::invokeMethod(m_search, "reset");
            QTRY_COMPARE(overlay->property("morph").toReal(), 0.0);
        }
        // A host that knows the ring before it opens.
        QMetaObject::invokeMethod(overlay, "prepare", Q_ARG(QVariant, level(0, 9, u"c"_s)));
        QCOMPARE(shown().size(), 9);
        QCOMPARE(shown().last(), u"c8"_s);
    }

    // A result that stays from one key to the next keeps its row and the
    // icon in it; only a new one gets a row of its own. (Each key made every
    // row anew, and every icon went blank for 60 to 100 ms.)
    void resultsKeepTheirRows()
    {
        auto *overlay = m_root->property("overlay").value<QQuickItem *>();
        QMetaObject::invokeMethod(m_search, "reset");
        // In a window that is drawn: only then are the rows laid out.
        QQuickWindow window;
        window.resize(1280, 800);
        auto *rootItem = qobject_cast<QQuickItem *>(m_root.get());
        QVERIFY(rootItem);
        rootItem->setParentItem(window.contentItem());
        const auto out = qScopeGuard([this, rootItem] {
            QMetaObject::invokeMethod(m_search, "reset");
            rootItem->setParentItem(nullptr);
        });
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        const auto rows = [overlay] {
            QMap<QString, QQuickItem *> out;
            QList<QQuickItem *> todo{overlay->findChild<QQuickItem *>(u"results"_s)};
            while (!todo.isEmpty()) {
                QQuickItem *item = todo.takeFirst();
                if (item->objectName() == u"resultRow"_s) {
                    QVariant data = item->property("modelData");
                    if (data.canConvert<QJSValue>()) {
                        data = data.value<QJSValue>().toVariant();
                    }
                    out.insert(data.toMap().value(u"key"_s).toString(), item);
                }
                todo << item->childItems();
            }
            return out;
        };
        const auto keys = [this] {
            QStringList out;
            for (const QVariant &g : m_search->property("groups").toList()) {
                for (const QVariant &r : g.toMap().value(u"rows"_s).toList()) {
                    out << r.toMap().value(u"key"_s).toString();
                }
            }
            return out;
        };
        // "s" finds several of the home menu's slices, "se" fewer of them.
        QMetaObject::invokeMethod(m_search, "start", Q_ARG(QString, u"s"_s), Q_ARG(QString, QString()), Q_ARG(QString, QString()));
        QTest::qWait(400); // the icons are there
        const QMap<QString, QQuickItem *> before = rows();
        const QStringList first = keys();
        QVERIFY2(first.size() >= 3, qPrintable(first.join(u", ")));
        QCOMPARE(QSet<QString>(first.cbegin(), first.cend()).size(), first.size()); // one key each
        QCOMPARE(before.size(), first.size());
        QHash<QQuickItem *, QPointer<QQuickItem>> icons;
        for (QQuickItem *row : before) {
            auto *icon = row->findChild<QQuickItem *>(u"resultIcon"_s);
            QVERIFY(icon);
            icons.insert(row, icon);
        }
        key(Qt::Key_E, u"e"_s);
        const QStringList second = keys();
        const QMap<QString, QQuickItem *> after = rows();
        QCOMPARE(after.size(), second.size());
        int stayed = 0;
        for (const QString &k : second) {
            QVERIFY(after.contains(k));
            if (before.contains(k)) {
                ++stayed;
                QCOMPARE(after.value(k), before.value(k));
                // Its icon too, at once: not made again a few frames later.
                QCOMPARE(after.value(k)->findChild<QQuickItem *>(u"resultIcon"_s), icons.value(after.value(k)).data());
            }
        }
        QVERIFY(stayed > 0);
        // In the list's order on screen.
        const auto inOrder = [&] {
            qreal last = -1;
            for (const QString &k : second) {
                const qreal y = after.value(k)->mapToItem(overlay, QPointF(0, 0)).y();
                if (y <= last) {
                    return false;
                }
                last = y;
            }
            return true;
        };
        QTRY_VERIFY(inOrder());
        // And back: the ones that were gone are there again.
        key(Qt::Key_Backspace);
        QCOMPARE(keys(), first);
        QCOMPARE(rows().size(), first.size());
        QMetaObject::invokeMethod(m_search, "reset");
        QCOMPARE(rows().size(), 0);
    }

    // A long list is made a few milliseconds per frame, from the top (a
    // common letter's forty rows held the program for 80 to 145 ms). What the
    // pie's slices fly to is there at once, the rest comes by itself, in
    // order, and a key typed meanwhile starts with what stays.
    void aLongListComesInSteps()
    {
        Isolated t;
        QVERIFY(isolated(t));
        QQuickWindow window;
        window.resize(1280, 800);
        auto *rootItem = qobject_cast<QQuickItem *>(t.root.get());
        rootItem->setParentItem(window.contentItem());
        const auto out = qScopeGuard([rootItem] { rootItem->setParentItem(nullptr); });
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        constexpr int many = 150;
        QString items;
        for (int i = 0; i < many; ++i) {
            items += uR"(%1{"id":"s%2","label":"%3 %2","action":{"type":"none"}})"_s.arg(i ? u","_s : QString()).arg(i).arg(i % 2 ? u"Sand"_s : u"Sea"_s);
        }
        t.search->setProperty("shellMenu", uR"({"format":"org.ticktock.menu","version":2,"menu":{"id":"home","label":"Home","items":[%1]}})"_s.arg(items));
        auto *list = t.overlay->findChild<QQuickItem *>(u"results"_s);
        QVERIFY(list);
        const auto rows = [list] {
            QList<QQuickItem *> found, todo{list};
            while (!todo.isEmpty()) {
                QQuickItem *item = todo.takeFirst();
                if (item->objectName() == u"resultRow"_s) {
                    found << item;
                }
                todo << item->childItems();
            }
            std::sort(found.begin(), found.end(), [list](QQuickItem *a, QQuickItem *b) {
                return a->mapToItem(list, QPointF()).y() < b->mapToItem(list, QPointF()).y();
            });
            return found;
        };
        const auto textOf = [](QQuickItem *row) {
            QVariant data = row->property("modelData");
            if (data.canConvert<QJSValue>()) {
                data = data.value<QJSValue>().toVariant();
            }
            return data.toMap().value(u"text"_s).toString();
        };
        const auto wanted = [&t] {
            QStringList out;
            for (const QVariant &g : t.search->property("groups").toList()) {
                for (const QVariant &r : g.toMap().value(u"rows"_s).toList()) {
                    out << r.toMap().value(u"text"_s).toString();
                }
            }
            return out;
        };
        const auto shown = [&] {
            QStringList out;
            for (QQuickItem *row : rows()) {
                out << textOf(row);
            }
            return out;
        };
        QMetaObject::invokeMethod(t.search, "start", Q_ARG(QString, u"s"_s), Q_ARG(QString, QString()), Q_ARG(QString, QString()));
        QVERIFY2(wanted().size() >= many, qPrintable(QString::number(wanted().size())));
        const qsizetype atOnce = rows().size();
        QVERIFY2(atOnce >= 5 && atOnce < many, qPrintable(QString::number(atOnce))); // what can be seen, not all
        // As far down as can be seen there is a row everywhere.
        qreal bottom = 0;
        QTest::qWait(0);
        for (QQuickItem *row : rows()) {
            bottom = std::max(bottom, row->mapToItem(list, QPointF(0, row->height())).y());
        }
        QVERIFY(bottom >= std::min(list->height(), list->property("contentHeight").toReal()) - 1);
        // A key while the rest is still coming.
        bool handled = false;
        QMetaObject::invokeMethod(t.search, "keyPressed", Q_RETURN_ARG(bool, handled), Q_ARG(int, Qt::Key_A), Q_ARG(QString, u"a"_s), Q_ARG(int, 0));
        QVERIFY(handled);
        QVERIFY(wanted().size() < many);
        QTRY_COMPARE(rows().size(), wanted().size());
        QTRY_COMPARE(shown(), wanted());
        // And back to the long list, all of it in the end.
        QMetaObject::invokeMethod(t.search, "keyPressed", Q_RETURN_ARG(bool, handled), Q_ARG(int, Qt::Key_Backspace), Q_ARG(QString, QString()), Q_ARG(int, 0));
        QTRY_COMPARE(rows().size(), wanted().size());
        QTRY_COMPARE(shown(), wanted());
        QMetaObject::invokeMethod(t.search, "reset");
        QCOMPARE(rows().size(), 0);
        QTest::qWait(50);
        QCOMPARE(rows().size(), 0); // nothing is still on its way
    }

    // The overlay can go while a search is in flight: the morph running, rows
    // registered, the capture timer pending. Nothing may touch a destroyed
    // delegate or the destroyed overlay (a crash seen in the integration CI's
    // context pies, 2026-12-06).
    void teardownMidFlight()
    {
        for (int round = 0; round < 3; ++round) {
            QQmlComponent c(&m_engine);
            c.setData(R"(
                import QtQuick
                import org.ticktock.homesearch
                Item {
                    width: 1280; height: 800
                    property alias search: search
                    property alias overlay: overlay
                    SearchController { id: search }
                    SearchOverlay {
                        id: overlay
                        anchors.fill: parent
                        controller: search
                        hubX: 500; hubY: 400
                        motionScale: 1
                        pieLevel: ({radius: 200, outerRadius: 226, spanStart: 0, span: 360,
                                    slices: [{id: "table", label: "Table", icon: "view-grid", iconX: 500, iconY: 300, iconSize: 40}]})
                    }
                })",
                      QUrl());
            std::unique_ptr<QObject> root(c.create());
            QVERIFY2(root, qPrintable(c.errorString()));
            auto *search = root->property("search").value<QObject *>();
            auto *overlay = root->property("overlay").value<QQuickItem *>();
            search->setProperty("shellMenu", m_search->property("shellMenu"));
            QMetaObject::invokeMethod(search, "start", Q_ARG(QString, QStringLiteral("t")), Q_ARG(QString, QString()), Q_ARG(QString, QString()),
                                      Q_ARG(QStringList, QStringList()));
            // Gone at different moments: before the rows exist, with the
            // capture pending, and mid-morph.
            QTest::qWait(round == 0 ? 0 : round == 1 ? 10 : 60);
            QCOMPARE(overlay->property("morph").toReal() <= 1.0, true);
            root.reset();
            QTest::qWait(60); // timers and animations that were pending must not fire into it
        }
    }

    // Esc in the middle of the morph: the search ends and the morph goes back
    // to the pie without ever sticking half-way.
    void escapeMidMorph()
    {
        QQmlComponent c(&m_engine);
        c.setData(R"(
            import QtQuick
            import org.ticktock.homesearch
            Item {
                width: 1280; height: 800
                property alias search: search
                property alias overlay: overlay
                SearchController { id: search }
                SearchOverlay { id: overlay; anchors.fill: parent; controller: search; hubX: 500; hubY: 400; motionScale: 1 }
            })",
                  QUrl());
        std::unique_ptr<QObject> root(c.create());
        QVERIFY2(root, qPrintable(c.errorString()));
        auto *search = root->property("search").value<QObject *>();
        auto *overlay = root->property("overlay").value<QQuickItem *>();
        search->setProperty("shellMenu", m_search->property("shellMenu"));
        QMetaObject::invokeMethod(search, "start", Q_ARG(QString, QStringLiteral("t")), Q_ARG(QString, QString()), Q_ARG(QString, QString()),
                                  Q_ARG(QStringList, QStringList()));
        QTest::qWait(40);
        bool handled = false;
        QMetaObject::invokeMethod(search, "keyPressed", Q_RETURN_ARG(bool, handled), Q_ARG(int, int(Qt::Key_Escape)), Q_ARG(QString, QString()), Q_ARG(int, 0));
        QVERIFY(handled);
        QVERIFY(!search->property("active").toBool());
        QTRY_COMPARE(overlay->property("morph").toReal(), 0.0);
        QVERIFY(!overlay->isVisible());
        // And a search can start again from there.
        QMetaObject::invokeMethod(search, "start", Q_ARG(QString, QStringLiteral("t")), Q_ARG(QString, QString()), Q_ARG(QString, QString()),
                                  Q_ARG(QStringList, QStringList()));
        QTRY_COMPARE(overlay->property("morph").toReal(), 1.0);
    }

    // Esc brings the pie back (rule 2.49), and the pie takes the next click
    // at once, while the overlay is still fading out over it. The overlay's
    // own mouse areas (the field, the rows) took that press, then the fade
    // ended and hid them mid-press: the click was lost (tick-tock-context-
    // pies' e2e.files, modal-pie-takes-a-click, on CI runners where the fade
    // took longer than the test's click). While the search is up the overlay
    // still holds the pointer (rule 1.11).
    void clicksReachThePieWhileTheOverlayFades()
    {
        QQmlComponent c(&m_engine);
        c.setData(R"(
            import QtQuick
            import org.ticktock.homesearch
            Item {
                width: 1280; height: 800
                property alias search: search
                property alias overlay: overlay
                property int piePresses: 0
                SearchController { id: search }
                // The pie's input, under the overlay as in the hosts.
                MouseArea { anchors.fill: parent; onPressed: parent.piePresses++ }
                SearchOverlay { id: overlay; anchors.fill: parent; controller: search; hubX: 500; hubY: 400; motionScale: 1 }
            })",
                  QUrl());
        std::unique_ptr<QObject> root(c.create());
        QVERIFY2(root, qPrintable(c.errorString()));
        auto *rootItem = qobject_cast<QQuickItem *>(root.get());
        auto *search = root->property("search").value<QObject *>();
        auto *overlay = root->property("overlay").value<QQuickItem *>();
        QVERIFY(rootItem && search && overlay);
        QQuickWindow window;
        window.resize(1280, 800);
        rootItem->setParentItem(window.contentItem());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        search->setProperty("shellMenu", m_search->property("shellMenu"));
        QMetaObject::invokeMethod(search, "start", Q_ARG(QString, QStringLiteral("t")), Q_ARG(QString, QString()), Q_ARG(QString, QString()),
                                  Q_ARG(QStringList, QStringList()));
        QTRY_COMPARE(overlay->property("morph").toReal(), 1.0);
        QTest::qWait(200); // the rows are laid out
        // The field beside the hub, and the first result row: each has a mouse area.
        const QPointF field = overlay->property("fieldCenter").toPointF();
        QQuickItem *row = nullptr;
        QList<QQuickItem *> todo{overlay->findChild<QQuickItem *>(u"results"_s)};
        while (!todo.isEmpty() && !row) {
            QQuickItem *item = todo.takeFirst();
            if (item && item->objectName() == u"resultRow"_s && item->isVisible() && item->height() > 0) {
                row = item;
            } else if (item) {
                todo << item->childItems();
            }
        }
        QVERIFY(row);
        const QPoint points[] = {overlay->mapToScene(field).toPoint(), row->mapToScene(QPointF(row->width() / 2, row->height() / 2)).toPoint()};
        // Up: the overlay holds the pointer, nothing reaches the pie.
        QTest::mouseClick(&window, Qt::LeftButton, {}, points[0]);
        QCOMPARE(root->property("piePresses").toInt(), 0);
        // Esc: the search ends, and the overlay fades out (slowed down here,
        // so the clicks below land in the fade).
        overlay->setProperty("motionScale", 20);
        bool handled = false;
        QMetaObject::invokeMethod(search, "keyPressed", Q_RETURN_ARG(bool, handled), Q_ARG(int, int(Qt::Key_Escape)), Q_ARG(QString, QString()), Q_ARG(int, 0));
        QVERIFY(handled);
        QVERIFY(!search->property("active").toBool());
        QTest::qWait(100);
        int clicks = 0;
        for (const QPoint &p : points) {
            QVERIFY2(overlay->isVisible() && overlay->property("morph").toReal() > 0, "the clicks must land while the overlay fades");
            QTest::mouseClick(&window, Qt::LeftButton, {}, p);
            ++clicks;
            QCOMPARE(root->property("piePresses").toInt(), clicks);
        }
        QTRY_VERIFY_WITH_TIMEOUT(!overlay->isVisible(), 10000);
        rootItem->setParentItem(nullptr);
    }

    // The panel takes the replaced pie's height and the plate's shape (rule
    // 2.44); the plates' sizes, drawn at a width of 680, scale with it, to
    // 0.6 at least (PLACEHOLDER); the results stay on the screen, above the
    // field when the pie was near the bottom.
    void platesFitTheScreen()
    {
        auto *overlay = m_root->property("overlay").value<QQuickItem *>();
        // Without a pie, the plate's own size.
        QCOMPARE(overlay->property("panelWidth").toReal(), 680.0);
        // The replaced pie's height, and the plate's shape (rule 2.44): a
        // full pie, a bottom edge fan and a corner fan of radius 200.
        overlay->setProperty("pieLevel", QVariantMap{{u"radius"_s, 200.0}, {u"outerRadius"_s, 200.0}, {u"spanStart"_s, 0.0}, {u"span"_s, 360.0}});
        QCOMPARE(overlay->property("panelHeight").toReal(), 400.0);
        QCOMPARE(overlay->property("panelWidth").toReal(), 400.0 * 1.35);
        // Without a published outer radius the pie as drawn is taken at the
        // theme's rim factor (ActiveTheme.outerRadiusFactor, 1.129 in Ember).
        overlay->setProperty("pieLevel", QVariantMap{{u"radius"_s, 200.0}, {u"spanStart"_s, 0.0}, {u"span"_s, 360.0}});
        QCOMPARE(overlay->property("panelHeight").toReal(), qRound(2 * 200.0 * 1.129) * 1.0); // whole pixels (HS-07)
        overlay->setProperty("pieLevel", QVariantMap{{u"radius"_s, 200.0}, {u"outerRadius"_s, 200.0}, {u"spanStart"_s, 0.0}, {u"span"_s, 360.0}});
        // HS-08 (the maintainer's decision): a fan's and a corner's panel is as
        // large as the full pie.
        overlay->setProperty("pieLevel", QVariantMap{{u"radius"_s, 200.0}, {u"outerRadius"_s, 200.0}, {u"spanStart"_s, 270.0}, {u"span"_s, 180.0}});
        QCOMPARE(qRound(overlay->property("panelHeight").toReal()), 400);
        overlay->setProperty("pieLevel", QVariantMap{{u"radius"_s, 200.0}, {u"outerRadius"_s, 200.0}, {u"spanStart"_s, 90.0}, {u"span"_s, 90.0}});
        QCOMPARE(qRound(overlay->property("panelHeight").toReal()), 400);
        overlay->setProperty("pieLevel", QVariantMap{{u"radius"_s, 200.0}, {u"outerRadius"_s, 200.0}, {u"spanStart"_s, 0.0}, {u"span"_s, 360.0}});

        overlay->setProperty("hubY", 790);
        QMetaObject::invokeMethod(m_search, "start", Q_ARG(QString, QStringLiteral("t")), Q_ARG(QString, QString()), Q_ARG(QString, QString()));
        QTRY_COMPARE(m_search->property("bestText").toString(), QStringLiteral("Table"));
        auto *panel = overlay->findChild<QQuickItem *>(QStringLiteral("panel"));
        auto *field = overlay->findChild<QQuickItem *>(QStringLiteral("field"));
        auto *results = overlay->findChild<QQuickItem *>(QStringLiteral("results"));
        QVERIFY(panel && field && results);
        // Near the bottom: the panel on the screen, the list above the field.
        QCOMPARE(panel->y() + panel->height(), 800.0);
        QVERIFY(results->height() > 0);
        QVERIFY(results->y() >= panel->y());
        QVERIFY(results->y() + results->height() <= field->y());

        overlay->setProperty("hubY", 300);
        QCOMPARE(field->y() + field->height() / 2, 300.0);
        QVERIFY(results->y() >= field->y() + field->height());
        QVERIFY(results->y() + results->height() <= panel->y() + panel->height());
        // HS-07: the panel, the field and the list on whole pixels, for
        // radii that are not.
        for (const qreal radius : {200.0, 168.4, 137.7}) {
            overlay->setProperty("pieLevel", QVariantMap{{u"radius"_s, radius}, {u"spanStart"_s, 0.0}, {u"span"_s, 360.0}});
            overlay->setProperty("hubX", 500.5);
            for (QQuickItem *item : {panel, field, results}) {
                QCOMPARE(item->x(), std::round(item->x()));
                QCOMPARE(item->y(), std::round(item->y()));
                QCOMPARE(item->height(), std::round(item->height()));
            }
        }
        // HS-08: a corner fan's full-size panel stays whole on the screen,
        // shifted inward from each corner, its field as near the hub as fits.
        overlay->setProperty("pieLevel", QVariantMap{{u"radius"_s, 200.0}, {u"outerRadius"_s, 200.0}, {u"spanStart"_s, 90.0}, {u"span"_s, 90.0}});
        for (const QPointF corner : {QPointF(0, 0), QPointF(1280, 0), QPointF(0, 800), QPointF(1280, 800)}) {
            overlay->setProperty("hubX", corner.x());
            overlay->setProperty("hubY", corner.y());
            QVERIFY(panel->x() >= 0 && panel->y() >= 0);
            QVERIFY(panel->x() + panel->width() <= 1280 && panel->y() + panel->height() <= 800);
            QVERIFY(field->y() >= panel->y() && field->y() + field->height() <= panel->y() + panel->height());
            QCOMPARE(panel->height(), 400.0);
        }
        overlay->setProperty("hubX", 500);
        overlay->setProperty("pieLevel", QVariant());
        overlay->setProperty("hubY", 400);
        QVERIFY(key(Qt::Key_Escape));
    }

    // HS-05: a long query keeps its end left of the hub button, and the
    // chip stays inside the field. HS-06: the hub button's dots are round,
    // anti-aliased and on whole pixels. HS-09: rows take hover.
    void longQueryAndHubButton()
    {
        auto *overlay = m_root->property("overlay").value<QQuickItem *>();
        QMetaObject::invokeMethod(m_search, "start", Q_ARG(QString, u"h"_s), Q_ARG(QString, u"tide-tables.pdf"_s), Q_ARG(QString, QString()));
        for (int i = 0; i < 80; ++i) {
            key(Qt::Key_A, u"a"_s);
        }
        QCOMPARE(m_search->property("query").toString().size(), 81);
        QTRY_COMPARE(overlay->property("morph").toReal(), 1.0);
        auto *field = overlay->findChild<QQuickItem *>(u"field"_s);
        auto *caret = overlay->findChild<QQuickItem *>(u"caret"_s);
        auto *chip = overlay->findChild<QQuickItem *>(u"chip"_s);
        auto *hub = overlay->findChild<QQuickItem *>(u"hubButton"_s);
        QVERIFY(field && caret && chip && hub);
        QCOMPARE(m_search->property("chip").toString(), u"tide-tables.pdf"_s);
        const qreal hubLeft = hub->mapToItem(field, QPointF(0, 0)).x();
        QVERIFY2(caret->mapToItem(field, QPointF(caret->width(), 0)).x() <= hubLeft, "the caret runs under the hub button");
        QVERIFY2(chip->mapToItem(field, QPointF(chip->width(), 0)).x() <= hubLeft, "the chip runs under the hub button");
        int dots = 0;
        QList<QQuickItem *> items;
        auto walk = [&](auto &&self, QQuickItem *item) -> void {
            items << item;
            for (QQuickItem *child : item->childItems()) {
                self(self, child);
            }
        };
        walk(walk, hub); // Repeater delegates hang in the item tree only
        for (QQuickItem *dot : items) {
            if (dot->objectName() == u"hubDot"_s) {
                ++dots;
                QVERIFY(dot->antialiasing());
                QCOMPARE(dot->property("radius").toReal(), dot->width() / 2);
                QCOMPARE(dot->x(), std::round(dot->x()));
                QCOMPARE(dot->y(), std::round(dot->y()));
            }
        }
        QCOMPARE(dots, 10);
        QMetaObject::invokeMethod(m_search, "reset");
    }

    // The caret sits on the end of the query, no gap after the last letter
    // (the maintainer, on a 1.25 output): within 1 logical pixel of the
    // text's advance, measured apart with the field's own font, for
    // proportional text. Run again at QT_SCALE_FACTOR=1.25 (tests/CMakeLists.txt).
    void caretAtTheEndOfTheText()
    {
        auto *overlay = m_root->property("overlay").value<QQuickItem *>();
        for (const QString &query : {u"kon"_s, u"WWW"_s, u"iii"_s}) {
            QMetaObject::invokeMethod(m_search, "start", Q_ARG(QString, query.left(1)), Q_ARG(QString, QString()), Q_ARG(QString, QString()));
            for (const QChar c : query.mid(1)) {
                key(Qt::Key(Qt::Key_A + (c.toLower().unicode() - u'a')), QString(c));
            }
            QCOMPARE(m_search->property("query").toString(), query);
            QTRY_COMPARE(overlay->property("morph").toReal(), 1.0);
            auto *field = overlay->findChild<QQuickItem *>(u"field"_s);
            auto *shown = overlay->findChild<QQuickItem *>(u"queryText"_s);
            auto *caret = overlay->findChild<QQuickItem *>(u"caret"_s);
            QVERIFY(field && shown && caret);
            QTRY_COMPARE(shown->property("text").toString(), query);
            const qreal advance = QFontMetricsF(shown->property("font").value<QFont>()).horizontalAdvance(query);
            const qreal textEnd = shown->mapToItem(field, QPointF(advance, 0)).x();
            const qreal caretAt = caret->mapToItem(field, QPointF(0, 0)).x();
            QVERIFY2(std::abs(caretAt - textEnd) <= 1.0,
                     qPrintable(u"\"%1\": the caret at %2, the text ends at %3 (device pixel ratio %4)"_s.arg(query)
                                    .arg(caretAt)
                                    .arg(textEnd)
                                    .arg(overlay->window() ? overlay->window()->devicePixelRatio() : 0.0)));
            QMetaObject::invokeMethod(m_search, "reset");
        }
    }

    // HS-10: an input method's text (a dead key, Compose, an IME) types
    // into the field, and what it is composing shows after the query.
    void inputMethodText()
    {
        auto *overlay = m_root->property("overlay").value<QQuickItem *>();
        QMetaObject::invokeMethod(m_search, "start", Q_ARG(QString, u"a"_s), Q_ARG(QString, QString()), Q_ARG(QString, QString()));
        auto *sink = overlay->findChild<QQuickItem *>(u"imeSink"_s);
        auto *shown = overlay->findChild<QQuickItem *>(u"queryText"_s);
        QVERIFY(sink && shown);
        QVERIFY(sink->flags() & QQuickItem::ItemAcceptsInputMethod);
        QInputMethodEvent composing(u"ka"_s, {});
        QCoreApplication::sendEvent(sink, &composing);
        QCOMPARE(shown->property("text").toString(), u"aka"_s);
        QCOMPARE(m_search->property("query").toString(), u"a"_s);
        QInputMethodEvent commit;
        commit.setCommitString(u"é東"_s);
        QCoreApplication::sendEvent(sink, &commit);
        QCOMPARE(m_search->property("query").toString(), u"aé東"_s);
        QCOMPARE(shown->property("text").toString(), u"aé東"_s);
        QVERIFY(m_search->property("active").toBool());
        QMetaObject::invokeMethod(m_search, "reset");
    }

    // HS-19: Backspace held on an empty field stays in the search; a fresh
    // press brings back the pie.
    void heldBackspaceStopsAtAnEmptyField()
    {
        auto *overlay = m_root->property("overlay").value<QQuickItem *>();
        QSignalSpy restore(m_search, SIGNAL(restoreRequested()));
        QMetaObject::invokeMethod(m_search, "start", Q_ARG(QString, u"a"_s), Q_ARG(QString, QString()), Q_ARG(QString, QString()));
        QTRY_COMPARE(overlay->property("morph").toReal(), 1.0);
        QKeyEvent first(QEvent::KeyPress, Qt::Key_Backspace, Qt::NoModifier, QString());
        QCoreApplication::sendEvent(overlay, &first);
        QCOMPARE(m_search->property("query").toString(), QString());
        for (int i = 0; i < 5; ++i) {
            QKeyEvent repeat(QEvent::KeyPress, Qt::Key_Backspace, Qt::NoModifier, QString(), true);
            QCoreApplication::sendEvent(overlay, &repeat);
        }
        QVERIFY(m_search->property("active").toBool());
        QCOMPARE(restore.size(), 0);
        QKeyEvent fresh(QEvent::KeyPress, Qt::Key_Backspace, Qt::NoModifier, QString());
        QCoreApplication::sendEvent(overlay, &fresh);
        QCOMPARE(restore.size(), 1);
    }

    void cleanupTestCase()
    {
        // KRunner starts its runners in threads; one of them (recent
        // documents, through Plasma Activities Stats) crashes if the process
        // quits while it is still starting without a D-Bus session. Let them
        // settle first.
        QTest::qWait(1500);
        m_root.reset();
        QTest::qWait(200);
        QFile::remove(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/krunnerrc"_s);
    }
};

QTEST_MAIN(RendererTest)
#include "renderer_test.moc"
