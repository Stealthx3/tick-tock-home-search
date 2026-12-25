// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// ticktock-home-test-copier <log> <expected> <copy>...: a window for the
// clipboard reel's end-to-end test. Each press of C copies the next <copy>
// (with "secret:" in front, marked as a password manager's secret,
// x-kde-passwordManagerHint), with the key's own input serial, as an app
// copies. Shift+Insert, the reel's paste, compares the clipboard with
// <expected>. The log says "active", "copied <n>", then "owned <n>" or
// "refused <n>" (whether the copy became the clipboard, a quarter second
// later, unless the next copy came first), and "paste match" or "paste
// other": never the text itself (nothing copied is ever printed).

#include <QClipboard>
#include <QFile>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMimeData>
#include <QPainter>
#include <QRasterWindow>
#include <QTimer>

static void note(const QString &log, const QString &line)
{
    QFile f(log);
    if (f.open(QIODevice::Append)) {
        f.write((line + QLatin1Char('\n')).toUtf8());
    }
}

class CopyWindow : public QRasterWindow
{
public:
    CopyWindow(const QString &log, const QString &expected, const QStringList &copies)
        : m_log(log)
        , m_expected(expected)
        , m_copies(copies)
    {
        setTitle(QStringLiteral("Copier"));
        resize(400, 300);
        connect(this, &QWindow::activeChanged, this, [this] {
            note(m_log, isActive() ? QStringLiteral("active") : QStringLiteral("inactive"));
        });
    }

protected:
    void keyPressEvent(QKeyEvent *event) override
    {
        if (event->key() == Qt::Key_C && m_next < m_copies.size()) {
            QString text = m_copies.at(m_next++);
            auto *data = new QMimeData;
            if (text.startsWith(QLatin1String("secret:"))) {
                text = text.mid(7);
                data->setData(QStringLiteral("x-kde-passwordManagerHint"), "secret");
            }
            data->setText(text);
            QGuiApplication::clipboard()->setMimeData(data);
            note(m_log, QStringLiteral("copied %1").arg(m_next));
            // Whether KWin took the copy: it cancels a copy whose input
            // serial is older than the current selection's, and Qt then
            // owns no clipboard (test-clipboard.sh).
            const qsizetype n = m_next;
            QTimer::singleShot(250, this, [this, n] {
                if (n == m_next) {
                    note(m_log, (QGuiApplication::clipboard()->ownsClipboard() ? QStringLiteral("owned %1") : QStringLiteral("refused %1")).arg(n));
                }
            });
        } else if (event->key() == Qt::Key_Insert && (event->modifiers() & Qt::ShiftModifier)) {
            note(m_log, QGuiApplication::clipboard()->text() == m_expected ? QStringLiteral("paste match") : QStringLiteral("paste other"));
        }
    }
    void paintEvent(QPaintEvent *) override
    {
        QPainter(this).fillRect(QRect(QPoint(), size()), isActive() ? Qt::darkCyan : Qt::gray);
    }

private:
    QString m_log;
    QString m_expected;
    QStringList m_copies;
    qsizetype m_next = 0;
};

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    const QStringList args = app.arguments();
    if (args.size() < 4) {
        return 2;
    }
    CopyWindow window(args.at(1), args.at(2), args.mid(3));
    window.show();
    return app.exec();
}
