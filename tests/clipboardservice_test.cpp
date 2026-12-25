// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The clipboard history's host (src/host/homeapp/clipboardservice.h) on the
// offscreen platform, whose clipboard is in this process: what is kept and
// what never is (a password manager's secret, a file manager's file list,
// the primary selection), offering a copy again, the app that copied it
// quitting, the settings, and that nothing copied ever reaches the log.
// Made-up text only.

#include "clipboardservice.h"
#include "homesettings.h"

#include <QBuffer>
#include <QClipboard>
#include <QGuiApplication>
#include <QImage>
#include <QMimeData>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTest>
#include <QUrl>

#include <KConfigGroup>
#include <KSharedConfig>

using namespace Qt::StringLiterals;

namespace
{
/// Every message any test makes, to check that none carries a copy.
QStringList messages;
QtMessageHandler previous = nullptr;
void collect(QtMsgType type, const QMessageLogContext &context, const QString &text)
{
    messages << text;
    if (previous) {
        previous(type, context, text);
    }
}

/// A marker no message may ever contain.
const QString marker = u"tt-marker-5b19c0"_s;

void copy(QMimeData *data, QClipboard::Mode mode = QClipboard::Clipboard)
{
    QGuiApplication::clipboard()->setMimeData(data, mode);
    QCoreApplication::processEvents();
}

void copyText(const QString &text)
{
    auto *data = new QMimeData;
    data->setText(text);
    copy(data);
}

QByteArray png(int w, int h)
{
    QImage image(w, h, QImage::Format_RGB32);
    image.fill(Qt::darkCyan);
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return bytes;
}
} // namespace

class ClipboardServiceTest : public QObject
{
    Q_OBJECT

    std::unique_ptr<ClipboardService> service;
    ClipboardThumbnails *thumbnails = nullptr;

    void writeSetting(const char *key, const QVariant &value)
    {
        KConfigGroup g = HomeSettings::self()->sharedConfig()->group(u"Clipboard"_s);
        g.writeEntry(key, value);
        g.sync();
        HomeSettings::self()->load();
        service->reloadSettings();
    }

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        previous = qInstallMessageHandler(collect);
    }

    void init()
    {
        KSharedConfig::openConfig(u"ticktockrc"_s)->deleteGroup(u"Clipboard"_s);
        KSharedConfig::openConfig(u"ticktockrc"_s)->sync();
        HomeSettings::self()->load();
        QGuiApplication::clipboard()->clear();
        delete thumbnails;
        thumbnails = new ClipboardThumbnails;
        service = std::make_unique<ClipboardService>(thumbnails);
        service->sendKeys = [] {
            return true; // never the session's own keyboard
        };
    }

    void cleanup()
    {
        service.reset();
    }

    void cleanupTestCase()
    {
        delete thumbnails;
        qInstallMessageHandler(previous);
        // Nothing copied in any test reached a message.
        for (const QString &m : std::as_const(messages)) {
            QVERIFY2(!m.contains(marker), "a message carried copied text");
        }
    }

    void keepsTextNewestFirst()
    {
        copyText(u"first "_s + marker);
        auto *rich = new QMimeData;
        rich->setText(u"second"_s);
        rich->setHtml(u"<b>second</b>"_s);
        copy(rich);
        const auto &entries = service->history().entries();
        QCOMPARE(entries.size(), std::size_t(2));
        QCOMPARE(QString::fromStdString(entries[0].text), u"second"_s);
        QCOMPARE(QString::fromStdString(entries[0].html), u"<b>second</b>"_s);
        QVERIFY(service->reelJson().contains(QRegularExpression(u"\"order\":\\s*\"kept\""_s)));
    }

    void neverASecret()
    {
        // KeePassXC and other password managers mark their copies so.
        auto *secret = new QMimeData;
        secret->setText(u"hunter2 "_s + marker);
        secret->setData(u"x-kde-passwordManagerHint"_s, "secret");
        copy(secret);
        QCOMPARE(service->history().size(), std::size_t(0));
        QCOMPARE(service->skippedSecrets(), 1);
    }

    void neverTheSelection()
    {
        auto *selected = new QMimeData;
        selected->setText(u"selected "_s + marker);
        copy(selected, QClipboard::Selection);
        QCOMPARE(service->history().size(), std::size_t(0));
    }

    void neverAFileList()
    {
        // Dolphin's copy: local files (the maintainer, 2026-12-24).
        auto *files = new QMimeData;
        files->setUrls({QUrl::fromLocalFile(u"/tmp/a.txt"_s), QUrl::fromLocalFile(u"/tmp/b.txt"_s)});
        copy(files);
        auto *cut = new QMimeData;
        cut->setText(u"/tmp/c.txt"_s);
        cut->setData(u"application/x-kde-cutselection"_s, "1");
        copy(cut);
        QCOMPARE(service->history().size(), std::size_t(0));
        QCOMPARE(service->skippedFiles(), 2);
        // A browser's link is a web URL: kept.
        auto *link = new QMimeData;
        link->setUrls({QUrl(u"https://kde.org/"_s)});
        copy(link);
        QCOMPARE(service->history().size(), std::size_t(1));
    }

    void imagesUnderTheCapWithAThumbnail()
    {
        auto *data = new QMimeData;
        data->setData(u"image/png"_s, png(640, 480));
        copy(data);
        QCOMPARE(service->history().size(), std::size_t(1));
        const auto &e = service->history().entries()[0];
        QVERIFY(e.kind == ticktock::homesearch::ClipboardEntry::Kind::Image);
        QCOMPARE(e.width, 640);
        QCOMPARE(e.height, 480);
        QSize size;
        const QImage thumb = thumbnails->requestImage(QString::number(e.id), &size, QSize());
        QVERIFY(!thumb.isNull());
        QVERIFY(size.width() <= 256 && size.height() <= 256);
        QVERIFY(service->reelJson().contains(u"image://ticktock-clipboard/%1"_s.arg(e.id)));
        // Over the cap: not kept.
        writeSetting("MaxImageBytes", 64);
        auto *large = new QMimeData;
        large->setData(u"image/png"_s, png(300, 300));
        copy(large);
        QCOMPARE(service->history().size(), std::size_t(1));
        // Images off: they go.
        writeSetting("KeepImages", false);
        QCOMPARE(service->history().size(), std::size_t(0));
    }

    void offeringAgainKeepsNoDouble()
    {
        copyText(u"older"_s);
        copyText(u"newer"_s);
        const quint64 older = service->history().entries()[1].id;
        QVERIFY(service->offer(older, false));
        QCoreApplication::processEvents();
        QCOMPARE(service->history().size(), std::size_t(2)); // our own offer is not kept again
        QCOMPARE(service->history().entries()[0].id, older);
        QCOMPARE(QGuiApplication::clipboard()->text(), u"older"_s);
        QVERIFY(QGuiApplication::clipboard()->mimeData()->hasFormat(QString::fromLatin1(ClipboardService::OwnFormat)));
        QVERIFY(!service->offer(9999, false));
    }

    void pastingAsPlainTextDropsTheHtml()
    {
        auto *rich = new QMimeData;
        rich->setText(u"bold"_s);
        rich->setHtml(u"<b>bold</b>"_s);
        copy(rich);
        QVERIFY(service->offer(service->history().entries()[0].id, true));
        QVERIFY(!QGuiApplication::clipboard()->mimeData()->hasHtml());
        QCOMPARE(QGuiApplication::clipboard()->text(), u"bold"_s);
    }

    void theOwnerQuitting()
    {
        copyText(u"kept on"_s);
        QGuiApplication::clipboard()->clear(); // the app that copied it quit
        QCoreApplication::processEvents();
        QCOMPARE(QGuiApplication::clipboard()->text(), u"kept on"_s);
        // Off: the clipboard stays empty.
        writeSetting("KeepAfterOwnerQuits", false);
        QGuiApplication::clipboard()->clear();
        QCoreApplication::processEvents();
        QCOMPARE(QGuiApplication::clipboard()->text(), QString());
    }

    void removeAndClear()
    {
        copyText(u"a"_s);
        copyText(u"b"_s);
        QVERIFY(service->remove(service->history().entries()[0].id));
        QCOMPARE(service->history().size(), std::size_t(1));
        service->clear();
        QCOMPARE(service->history().size(), std::size_t(0));
        QVERIFY(service->reelJson().contains(u"Nothing copied yet"_s));
    }

    void offKeepsNothing()
    {
        copyText(u"before"_s);
        writeSetting("Enabled", false);
        QCOMPARE(service->history().size(), std::size_t(0)); // turned off: forgotten
        copyText(u"after "_s + marker);
        QCOMPARE(service->history().size(), std::size_t(0));
    }

    void boundedByTheSetting()
    {
        writeSetting("MaxEntries", 3);
        for (int i = 0; i < 5; ++i) {
            copyText(u"entry %1"_s.arg(i));
        }
        QCOMPARE(service->history().size(), std::size_t(3));
        QCOMPARE(QString::fromStdString(service->history().entries()[0].text), u"entry 4"_s);
    }
};

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    ClipboardServiceTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "clipboardservice_test.moc"
