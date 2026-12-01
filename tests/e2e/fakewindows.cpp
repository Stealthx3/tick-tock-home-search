// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// ticktock-home-fake-windows <log file>: stands in for tick-tock-windows and
// tick-tock-context-pies in the end-to-end test. It owns org.ticktock.Windows
// /Windows, as tick-tock-windows' docs/dbus-api.md describes it, and
// org.ticktock.ContextPies /ContextPies with ShowContextAt (context-pies#45),
// and appends "ShowOverview <source>" or "ShowContextAt <x> <y> <input>" to
// the log file for each call.

#include <QCoreApplication>
#include <QDBusConnection>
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
    auto bus = QDBusConnection::sessionBus();
    if (!bus.registerObject(QStringLiteral("/Windows"), &windows, QDBusConnection::ExportAllSlots)
        || !bus.registerService(QStringLiteral("org.ticktock.Windows"))
        || !bus.registerObject(QStringLiteral("/ContextPies"), &contextPies, QDBusConnection::ExportAllSlots)
        || !bus.registerService(QStringLiteral("org.ticktock.ContextPies"))) {
        qCritical("ticktock-home-fake-windows: cannot register on the session bus");
        return 1;
    }
    return app.exec();
}

#include "fakewindows.moc"
