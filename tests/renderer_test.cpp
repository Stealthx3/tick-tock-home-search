// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The renderer, offscreen: SearchController and SearchOverlay.qml from the
// built QML module. It needs no KRunner runner (the Plasma-free CI job has
// none), so it checks what the overlay adds itself: the shell's own slices,
// the keys, the quick-select hand-off and the drawing of groups.

#include <homemenu.h>
#include <menuformat.h>

#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QSignalSpy>
#include <QTest>

using namespace ticktock::homesearch;

class RendererTest : public QObject
{
    Q_OBJECT

    QQmlEngine m_engine;
    std::unique_ptr<QObject> m_root;
    QObject *m_search = nullptr;

    bool key(int k, const QString &text = QString(), int mods = 0)
    {
        bool handled = false;
        QMetaObject::invokeMethod(m_search, "keyPressed", Q_RETURN_ARG(bool, handled), Q_ARG(int, k), Q_ARG(QString, text), Q_ARG(int, mods));
        return handled;
    }

private Q_SLOTS:
    void initTestCase()
    {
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
        QMetaObject::invokeMethod(m_search, "start", Q_ARG(QString, QStringLiteral("t")), Q_ARG(QString, QString()), Q_ARG(QString, QString()));
        QVERIFY(m_search->property("active").toBool());
        QCOMPARE(m_search->property("query").toString(), QStringLiteral("t"));
        QTRY_COMPARE(m_search->property("bestText").toString(), QStringLiteral("Table"));
        const QVariantList groups = m_search->property("groups").toList();
        QVERIFY(!groups.isEmpty());
        const QVariantMap first = groups.first().toMap();
        QCOMPARE(first.value(QStringLiteral("title")).toString(), QStringLiteral("Tick-Tock"));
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
        QVERIFY(!m_search->property("active").toBool());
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
        QCOMPARE(m_search->property("groups").toList().first().toMap().value(QStringLiteral("title")).toString(), QStringLiteral("Actions"));
        key(Qt::Key_Backspace);
        QCOMPARE(m_search->property("chip").toString(), QStringLiteral("tide-tables.pdf"));
        key(Qt::Key_Backspace);
        QCOMPARE(m_search->property("chip").toString(), QString());
        QVERIFY(m_search->property("active").toBool());
        key(Qt::Key_S, QStringLiteral("s"));
        QTRY_VERIFY(m_search->property("bestText").toString() != QStringLiteral("Share")); // the whole system now
        QMetaObject::invokeMethod(m_search, "reset");
    }

    // The search plates are drawn at 1080p: on a lower screen they shrink
    // with it, to 0.8 at least (PLACEHOLDER); the results stay on the screen,
    // above the field when the pie was near the bottom.
    void platesFitTheScreen()
    {
        auto *overlay = m_root->property("overlay").value<QQuickItem *>();
        QCOMPARE(overlay->property("plateScale").toReal(), 0.8); // 800 high
        QCOMPARE(overlay->property("fieldWidth").toReal(), 680 * 0.8);
        m_root->setProperty("height", 1080);
        QCOMPARE(overlay->property("plateScale").toReal(), 1.0);
        QCOMPARE(overlay->property("fieldWidth").toReal(), 680.0);
        m_root->setProperty("height", 1440);
        QCOMPARE(overlay->property("plateScale").toReal(), 1.0);
        m_root->setProperty("height", 800);

        overlay->setProperty("hubY", 790);
        QMetaObject::invokeMethod(m_search, "start", Q_ARG(QString, QStringLiteral("t")), Q_ARG(QString, QString()), Q_ARG(QString, QString()));
        QTRY_COMPARE(m_search->property("bestText").toString(), QStringLiteral("Table"));
        auto *field = overlay->findChild<QQuickItem *>(QStringLiteral("field"));
        auto *results = overlay->findChild<QQuickItem *>(QStringLiteral("results"));
        QVERIFY(field && results);
        QCOMPARE(field->y() + field->height(), 800.0);
        const QVariantMap layout = results->property("layout").toMap();
        QVERIFY2(results->height() > 0,
                 qPrintable(QStringLiteral("list %1, room above %2, below %3, field at %4, groups %5")
                                .arg(layout.value(QStringLiteral("total")).toReal())
                                .arg(results->property("roomAbove").toReal())
                                .arg(results->property("roomBelow").toReal())
                                .arg(field->y())
                                .arg(m_search->property("groups").toList().size())));
        QVERIFY(results->y() >= 0);
        QVERIFY(results->y() + results->height() <= field->y());

        overlay->setProperty("hubY", 400);
        QVERIFY(results->y() >= field->y() + field->height());
        QVERIFY(results->y() + results->height() <= 800);
        QVERIFY(key(Qt::Key_Escape));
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
    }
};

QTEST_MAIN(RendererTest)
#include "renderer_test.moc"
