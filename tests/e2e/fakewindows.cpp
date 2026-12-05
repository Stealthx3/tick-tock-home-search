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
// test's private bus: RestartUnit appends "RestartUnit <unit> <mode>".

#include <QCoreApplication>
#include <QDBusConnection>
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
        QFile f(m_log);
        if (f.open(QIODevice::Append)) {
            f.write(QStringLiteral("ShowContextAt %1 %2 %3\n").arg(x).arg(y).arg(input).toUtf8());
        }
        return true;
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
        return QDBusObjectPath(QStringLiteral("/org/freedesktop/systemd1/job/1"));
    }

private:
    QString m_log;
};

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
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
