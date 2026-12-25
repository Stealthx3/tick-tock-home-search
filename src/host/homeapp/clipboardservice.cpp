// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "clipboardservice.h"

#include "homesettings.h"

#include <menuformat.h>

#include <KSystemClipboard>

#include <QBuffer>
#include <QDateTime>
#include <QImageReader>
#include <QMimeData>
#include <QMutexLocker>
#include <QSet>
#include <QUrl>

using namespace Qt::StringLiterals;
using ticktock::homesearch::ClipboardEntry;
using ticktock::homesearch::ClipboardHistory;
using ticktock::homesearch::ClipboardLimits;

namespace
{
/// Thumbnails for the hub: at most this many pixels on a side.
constexpr int thumbnailSide = 256;

const char *kindName(const ClipboardEntry &e)
{
    return e.kind == ClipboardEntry::Kind::Image ? "an image" : "a text";
}

/// "now", "2 min ago", "3 h ago", "2 days ago" (PLACEHOLDER words; the home
/// pie's words are English until the shell is translated).
QString age(qint64 copiedAt, qint64 now)
{
    const qint64 s = std::max<qint64>(0, (now - copiedAt) / 1000);
    if (s < 60) {
        return u"now"_s;
    }
    if (s < 3600) {
        return u"%1 min ago"_s.arg(s / 60);
    }
    if (s < 86400) {
        return u"%1 h ago"_s.arg(s / 3600);
    }
    const qint64 days = s / 86400;
    return days == 1 ? u"yesterday"_s : u"%1 days ago"_s.arg(days);
}

/// The copy is a file manager's list of files (Dolphin's copy or cut): not
/// kept (the maintainer, 2026-12-24). A link copied from a browser has web
/// URLs, so it stays.
bool isFileList(const QMimeData *data)
{
    if (data->hasFormat(u"application/x-kde-cutselection"_s)) {
        return true;
    }
    if (!data->hasUrls()) {
        return false;
    }
    const QList<QUrl> urls = data->urls();
    return !urls.isEmpty() && std::all_of(urls.cbegin(), urls.cend(), [](const QUrl &u) {
        return u.isLocalFile();
    });
}

/// The image's own bytes as offered: PNG when there is one, else the first
/// image type.
QString imageFormatOf(const QMimeData *data)
{
    const QStringList formats = data->formats();
    if (formats.contains(u"image/png"_s)) {
        return u"image/png"_s;
    }
    for (const QString &f : formats) {
        if (f.startsWith(u"image/"_s)) {
            return f;
        }
    }
    return {};
}
} // namespace

ClipboardThumbnails::ClipboardThumbnails()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

QImage ClipboardThumbnails::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    QImage image;
    {
        QMutexLocker lock(&m_lock);
        image = m_images.value(id.toULongLong());
    }
    if (!image.isNull() && requestedSize.isValid() && (image.width() > requestedSize.width() || image.height() > requestedSize.height())) {
        image = image.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    if (size) {
        *size = image.size();
    }
    return image;
}

void ClipboardThumbnails::put(quint64 id, const QImage &thumbnail)
{
    QMutexLocker lock(&m_lock);
    m_images.insert(id, thumbnail);
}

void ClipboardThumbnails::drop(quint64 id)
{
    QMutexLocker lock(&m_lock);
    m_images.remove(id);
}

void ClipboardThumbnails::retain(const QSet<quint64> &ids)
{
    QMutexLocker lock(&m_lock);
    for (auto it = m_images.begin(); it != m_images.end();) {
        it = ids.contains(it.key()) ? std::next(it) : m_images.erase(it);
    }
}

void ClipboardThumbnails::clear()
{
    QMutexLocker lock(&m_lock);
    m_images.clear();
}

ClipboardService::ClipboardService(ClipboardThumbnails *thumbnails, QObject *parent)
    : QObject(parent)
    , m_clipboard(KSystemClipboard::instance())
    , m_thumbnails(thumbnails)
{
    sendKeys = [] {
        return sendPasteKeys();
    };
    reloadSettings();
    connect(m_clipboard, &KSystemClipboard::changed, this, &ClipboardService::onChanged);
}

ClipboardService::~ClipboardService()
{
    m_history.clear();
}

void ClipboardService::reloadSettings()
{
    HomeSettings *s = HomeSettings::self();
    ClipboardLimits limits;
    limits.maxEntries = s->clipboardMaxEntries();
    limits.maxTextBytes = s->clipboardMaxTextBytes();
    limits.maxImageBytes = s->clipboardMaxImageBytes();
    limits.maxTotalBytes = s->clipboardMaxTotalBytes();
    limits.keepImages = s->clipboardKeepImages();
    m_enabled = s->clipboardEnabled();
    m_keepAfterOwnerQuits = s->clipboardKeepAfterOwnerQuits();
    m_pasteOnPick = s->clipboardPasteOnPick();
    m_history.setLimits(limits);
    if (!m_enabled) {
        clear();
    }
    // Thumbnails of entries the new bounds dropped.
    if (m_thumbnails) {
        m_thumbnails->clear();
        for (const ClipboardEntry &e : m_history.entries()) {
            if (e.kind == ClipboardEntry::Kind::Image) {
                const QImage image = QImage::fromData(QByteArray::fromRawData(e.image.data(), qsizetype(e.image.size())));
                m_thumbnails->put(e.id, image.scaled(thumbnailSide, thumbnailSide, Qt::KeepAspectRatio, Qt::SmoothTransformation));
            }
        }
    }
}

bool ClipboardService::pasteOnPick() const
{
    return m_pasteOnPick;
}

void ClipboardService::onChanged(QClipboard::Mode mode)
{
    if (mode != QClipboard::Clipboard || !m_enabled) {
        return; // the primary selection is never kept
    }
    const QMimeData *data = m_clipboard->mimeData(QClipboard::Clipboard);
    if (!data || data->formats().isEmpty()) {
        // The app that owned it quit: offer the newest copy again.
        if (m_keepAfterOwnerQuits) {
            reofferNewest();
        }
        return;
    }
    if (data->hasFormat(QString::fromLatin1(OwnFormat))) {
        return; // our own offer
    }
    // A password manager's secret is never kept (Klipper's rule, historymodel.cpp).
    if (data->data(u"x-kde-passwordManagerHint"_s) == QByteArrayView("secret")) {
        ++m_skippedSecrets;
        qInfo("tick-tock-home: clipboard: a copy marked secret, not kept");
        return;
    }
    if (isFileList(data)) {
        ++m_skippedFiles;
        return;
    }
    keep(data);
}

void ClipboardService::keep(const QMimeData *data)
{
    ClipboardEntry e;
    e.copiedAt = QDateTime::currentMSecsSinceEpoch();
    if (data->hasText()) {
        // Text first, also when an image comes with it (KDE bug 491488).
        e.text = data->text().toStdString();
        if (data->hasHtml()) {
            e.html = data->html().toStdString();
        }
    } else if (const QString format = imageFormatOf(data); !format.isEmpty()) {
        const QByteArray bytes = data->data(format);
        if (bytes.size() > qsizetype(m_history.limits().maxImageBytes)) {
            qInfo("tick-tock-home: clipboard: an image of %lld bytes, over the cap: not kept", qlonglong(bytes.size()));
            return;
        }
        QBuffer buffer;
        buffer.setData(bytes);
        QImageReader reader(&buffer);
        const QSize size = reader.size();
        e.kind = ClipboardEntry::Kind::Image;
        e.image.assign(bytes.constData(), std::size_t(bytes.size()));
        e.imageType = format.toStdString();
        e.width = size.width();
        e.height = size.height();
    } else {
        return; // nothing this history keeps
    }
    const bool image = e.kind == ClipboardEntry::Kind::Image;
    const ClipboardHistory::Added added = m_history.add(std::move(e));
    switch (added) {
    case ClipboardHistory::Added::Kept:
        if (image && m_thumbnails) {
            const ClipboardEntry *kept = m_history.newest();
            const QImage full = QImage::fromData(QByteArray::fromRawData(kept->image.data(), qsizetype(kept->image.size())));
            m_thumbnails->put(kept->id, full.scaled(thumbnailSide, thumbnailSide, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        }
        qInfo("tick-tock-home: clipboard: kept %s (%zu kept)", image ? "an image" : "a text", m_history.size());
        break;
    case ClipboardHistory::Added::MovedUp:
        break;
    case ClipboardHistory::Added::TooLarge:
        qInfo("tick-tock-home: clipboard: %s over the cap: not kept", image ? "an image" : "a text");
        return;
    case ClipboardHistory::Added::Refused:
        return;
    }
    // Thumbnails of entries that went past the bounds.
    if (m_thumbnails) {
        QSet<quint64> live;
        for (const ClipboardEntry &k : m_history.entries()) {
            live.insert(k.id);
        }
        m_thumbnails->retain(live);
    }
    Q_EMIT changed();
}

QMimeData *ClipboardService::mimeOf(const ClipboardEntry &e, bool plain) const
{
    auto *data = new QMimeData;
    if (e.kind == ClipboardEntry::Kind::Image) {
        data->setData(QString::fromStdString(e.imageType), QByteArray(e.image.data(), qsizetype(e.image.size())));
    } else {
        data->setText(QString::fromStdString(e.text));
        if (!plain && !e.html.empty()) {
            data->setHtml(QString::fromStdString(e.html));
        }
    }
    data->setData(QString::fromLatin1(OwnFormat), QByteArrayLiteral("1"));
    return data;
}

void ClipboardService::reofferNewest()
{
    if (const ClipboardEntry *top = m_history.newest()) {
        // Said, so a log shows why a copy never came: the clipboard went
        // empty instead (its app quit, or the compositor refused the app's
        // copy and dropped the one before it).
        qInfo("tick-tock-home: clipboard: emptied by its owner; %s offered again", kindName(*top));
        m_clipboard->setMimeData(mimeOf(*top, false), QClipboard::Clipboard);
    }
}

bool ClipboardService::offer(quint64 id, bool plain)
{
    const ClipboardEntry *e = m_history.find(id);
    if (!e) {
        return false;
    }
    m_clipboard->setMimeData(mimeOf(*e, plain), QClipboard::Clipboard);
    // The selection too: Shift+Insert pastes it in terminals.
    m_clipboard->setMimeData(mimeOf(*e, plain), QClipboard::Selection);
    m_history.moveToTop(id, QDateTime::currentMSecsSinceEpoch());
    qInfo("tick-tock-home: clipboard: %s offered again%s", kindName(*m_history.newest()), plain ? " as plain text" : "");
    Q_EMIT changed();
    return true;
}

bool ClipboardService::remove(quint64 id)
{
    if (!m_history.remove(id)) {
        return false;
    }
    if (m_thumbnails) {
        m_thumbnails->drop(id);
    }
    qInfo("tick-tock-home: clipboard: one removed (%zu kept)", m_history.size());
    Q_EMIT changed();
    return true;
}

void ClipboardService::clear()
{
    const bool had = m_history.size() > 0;
    m_history.clear();
    if (m_thumbnails) {
        m_thumbnails->clear();
    }
    if (had) {
        qInfo("tick-tock-home: clipboard: history cleared");
        Q_EMIT changed();
    }
}

ticktock::homesearch::ClipboardWords ClipboardService::words() const
{
    ticktock::homesearch::ClipboardWords w;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    w.describe = [now](const ClipboardEntry &e) {
        const QString when = age(e.copiedAt, now);
        if (e.kind == ClipboardEntry::Kind::Image) {
            return u"%1×%2 · %3"_s.arg(e.width).arg(e.height).arg(when).toStdString();
        }
        return (e.html.empty() ? u"Text · %1"_s : u"Rich text · %1"_s).arg(when).toStdString();
    };
    return w;
}

QString ClipboardService::reelJson() const
{
    const auto menu = ticktock::homesearch::clipboardReel(m_history, words(), [](std::uint64_t id) {
        return u"image://%1/%2"_s.arg(QLatin1String(ImageProvider)).arg(id).toStdString();
    });
    return QString::fromStdString(ticktock::pieengine::writeMenu(ticktock::pieengine::Menu{menu}));
}

QString ClipboardService::entryPieJson(quint64 id) const
{
    const ClipboardEntry *e = m_history.find(id);
    if (!e) {
        return {};
    }
    return QString::fromStdString(ticktock::pieengine::writeMenu(ticktock::pieengine::Menu{ticktock::homesearch::clipboardEntryPie(*e, words())}));
}
