// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// ticktock-home-test-window <title> <log file> [app id]: a plain window for the
// end-to-end tests (after tick-tock-input's tests/e2e/testwindow.cpp). It
// appends "<title> active" or "<title> inactive" to the log file whenever it
// gains or loses activation, "<title> started" when it starts, and "click
// <title>" and "key <text> <title>" for input it gets. With an
// app id, the window belongs to that app's desktop file, so KWin and KRunner
// see it as an open window of the app. The activation lines end with the process id, so
// windows with one title can be told apart.

#include <QFile>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QRasterWindow>

static void note(const QString &log, const QString &line)
{
    QFile f(log);
    if (f.open(QIODevice::Append)) {
        f.write((line + QLatin1Char('\n')).toUtf8());
    }
}

class TestWindow : public QRasterWindow
{
public:
    TestWindow(const QString &title, const QString &log)
        : m_log(log)
    {
        setTitle(title);
        resize(400, 300);
        connect(this, &QWindow::activeChanged, this, [this] {
            note(m_log, this->title() + (isActive() ? QStringLiteral(" active ") : QStringLiteral(" inactive ")) + QString::number(QCoreApplication::applicationPid()));
        });
    }

protected:
    void mousePressEvent(QMouseEvent *) override
    {
        note(m_log, QStringLiteral("click ") + title());
    }
    void keyPressEvent(QKeyEvent *event) override
    {
        note(m_log, QStringLiteral("key ") + event->text() + u' ' + title());
    }
    void paintEvent(QPaintEvent *) override
    {
        QPainter(this).fillRect(QRect(QPoint(), size()), isActive() ? Qt::darkCyan : Qt::gray);
    }

private:
    QString m_log;
};

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    if (argc < 3) {
        return 2;
    }
    if (argc > 3) {
        QGuiApplication::setDesktopFileName(QString::fromLocal8Bit(argv[3]));
    }
    TestWindow w(QString::fromLocal8Bit(argv[1]), QString::fromLocal8Bit(argv[2]));
    note(QString::fromLocal8Bit(argv[2]), w.title() + QStringLiteral(" started ") + QString::number(QCoreApplication::applicationPid()));
    w.show();
    return app.exec();
}
