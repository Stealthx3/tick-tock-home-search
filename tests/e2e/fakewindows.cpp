// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// ticktock-home-fake-windows <log file>: stands in for tick-tock-windows and
// tick-tock-context-pies in the end-to-end test. It owns org.ticktock.Windows
// /Windows, as tick-tock-windows' docs/dbus-api.md describes it, and
// org.ticktock.ContextPies /ContextPies with ShowContextAt (context-pies#45),
// and ShowAppActions (context-pies#49), and appends "ShowOverview <source>",
// "ShowContextAt <x> <y> <input>" or "ShowAppActions <app> <x> <y>" to the
// log file for each call. It also stands in for systemd's user manager on the
// test's private bus: RestartUnit appends "RestartUnit <unit> <mode>"; for
// The Timepiece's unit it then does what a restarted Timepiece does to the
// Table: KWin leaves the desktop it shows (its window maps), and
// org.ticktock.Timepiece comes back (LW-04). ShowContextAt also logs whether
// the home pie's window was still shown when it came (LW-02).

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusVariant>
#include <QTimer>
#include <QDBusObjectPath>
#include <QFile>
#include <QObject>

class FakeWindows : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ticktock.Windows")
public:
    explicit FakeWindows(QString log)
        : m_log(std::move(log))
    {
    }

public Q_SLOTS:
    void ShowOverview(const QString &source)
    {
        QFile f(m_log);
        if (f.open(QIODevice::Append)) {
            f.write(QStringLiteral("ShowOverview %1\n").arg(source).toUtf8());
        }
    }

private:
    QString m_log;
};

class FakeContextPies : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ticktock.ContextPies")
public:
    explicit FakeContextPies(QString log)
        : m_log(std::move(log))
    {
    }

public Q_SLOTS:
    bool ShowContextAt(int x, int y, const QString &input)
    {
        // The home pie calls without waiting: its window state can be asked now.
        QDBusMessage get = QDBusMessage::createMethodCall(QStringLiteral("org.ticktock.Home"), QStringLiteral("/Home"),
                                                          QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
        get << QStringLiteral("org.ticktock.Home") << QStringLiteral("WindowVisible");
        const QDBusReply<QDBusVariant> shown = QDBusConnection::sessionBus().call(get, QDBus::Block, 2000);
        const QString home = !shown.isValid() ? QStringLiteral("unknown") : shown.value().variant().toBool() ? QStringLiteral("shown") : QStringLiteral("hidden");
        QFile f(m_log);
        if (f.open(QIODevice::Append)) {
            f.write(QStringLiteral("ShowContextAt %1 %2 %3 home=%4\n").arg(x).arg(y).arg(input, home).toUtf8());
        }
        // Nothing with a context pie at x = 300 and 301 (the Table's turn),
        // nor at the x values in TT_FAKE_NO_CONTEXT_X (comma-separated).
        const QStringList none = qEnvironmentVariable("TT_FAKE_NO_CONTEXT_X").split(u',', Qt::SkipEmptyParts);
        return x != 300 && x != 301 && !none.contains(QString::number(x));
    }
    // Nothing to reopen at x = 300.
    bool ReopenLast(int x, int y)
    {
        QFile f(m_log);
        if (f.open(QIODevice::Append)) {
            f.write(QStringLiteral("ReopenLast %1 %2\n").arg(x).arg(y).toUtf8());
        }
        return x != 300;
    }
    bool ShowAppActions(const QString &app, int x, int y)
    {
        QFile f(m_log);
        if (f.open(QIODevice::Append)) {
            f.write(QStringLiteral("ShowAppActions %1 %2 %3\n").arg(app).arg(x).arg(y).toUtf8());
        }
        return true;
    }

private:
    QString m_log;
};

// tick-tock-table's method in plasmashell (table#124): no Table at x = 301.
class FakeTable : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ticktock.Table")
public:
    explicit FakeTable(QString log)
        : m_log(std::move(log))
    {
    }

public Q_SLOTS:
    bool ShowTablePieAt(int x, int y)
    {
        QFile f(m_log);
        if (f.open(QIODevice::Append)) {
            f.write(QStringLiteral("ShowTablePieAt %1 %2\n").arg(x).arg(y).toUtf8());
        }
        return x != 301;
    }

private:
    QString m_log;
};

class FakeTimepiece : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ticktock.Timepiece")
    Q_PROPERTY(QString Presence READ presence)
public:
    QString presence() const
    {
        return QStringLiteral("placed");
    }
};

class FakeSystemd : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.systemd1.Manager")
public:
    explicit FakeSystemd(QString log)
        : m_log(std::move(log))
    {
    }

public Q_SLOTS:
    QDBusObjectPath RestartUnit(const QString &name, const QString &mode)
    {
        QFile f(m_log);
        if (f.open(QIODevice::Append)) {
            f.write(QStringLiteral("RestartUnit %1 %2\n").arg(name, mode).toUtf8());
        }
        if (name == QLatin1String("app-org.ticktock.Timepiece@autostart.service")) {
            QTimer::singleShot(200, this, [] {
                QDBusMessage leave = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/KWin"), QStringLiteral("org.kde.KWin"),
                                                                    QStringLiteral("showDesktop"));
                leave << false;
                QDBusConnection::sessionBus().call(leave, QDBus::Block, 2000);
                static FakeTimepiece timepiece;
                auto bus = QDBusConnection::sessionBus();
                bus.registerObject(QStringLiteral("/Timepiece"), &timepiece, QDBusConnection::ExportAllProperties);
                bus.registerService(QStringLiteral("org.ticktock.Timepiece"));
            });
        }
        return QDBusObjectPath(QStringLiteral("/org/freedesktop/systemd1/job/1"));
    }

private:
    QString m_log;
};

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    // `--active-pie`: only stands in for another component's open pie, which
    // owns org.ticktock.ActivePie (LW-74), until killed.
    if (app.arguments().value(1) == QLatin1String("--active-pie")) {
        return QDBusConnection::sessionBus().registerService(QStringLiteral("org.ticktock.ActivePie")) ? app.exec() : 1;
    }
    // `--table <log file>`: only stands in for tick-tock-table's method in
    // plasmashell (table#124), until killed.
    if (app.arguments().value(1) == QLatin1String("--table") && app.arguments().size() > 2) {
        static FakeTable table(app.arguments().at(2));
        auto bus = QDBusConnection::sessionBus();
        return bus.registerObject(QStringLiteral("/org/ticktock/Table"), &table, QDBusConnection::ExportAllSlots)
                && bus.registerService(QStringLiteral("org.kde.plasmashell"))
            ? app.exec()
            : 1;
    }
    if (app.arguments().size() < 2) {
        qCritical("usage: ticktock-home-fake-windows <log file>");
        return 2;
    }
    FakeWindows windows(app.arguments().at(1));
    FakeContextPies contextPies(app.arguments().at(1));
    FakeSystemd systemd(app.arguments().at(1));
    auto bus = QDBusConnection::sessionBus();
    if (!bus.registerObject(QStringLiteral("/Windows"), &windows, QDBusConnection::ExportAllSlots)
        || !bus.registerService(QStringLiteral("org.ticktock.Windows"))
        || !bus.registerObject(QStringLiteral("/ContextPies"), &contextPies, QDBusConnection::ExportAllSlots)
        || !bus.registerService(QStringLiteral("org.ticktock.ContextPies"))
        || !bus.registerObject(QStringLiteral("/org/freedesktop/systemd1"), &systemd, QDBusConnection::ExportAllSlots)
        || !bus.registerService(QStringLiteral("org.freedesktop.systemd1"))) {
        qCritical("ticktock-home-fake-windows: cannot register on the session bus");
        return 1;
    }
    return app.exec();
}

#include "fakewindows.moc"
