// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Tick-Tock's clipboard history for the Meta+V reel (missing tools, line 15;
// the maintainer, 2026-12-23 and 2026-12-24). A Wayland client sees the
// clipboard only while it has the keyboard, so the copies are read through
// KGuiAddons' KSystemClipboard, which uses KWin's data-control protocol
// (ext_data_control_v1, else zwlr_data_control_v1), as Klipper does. KWin
// offers it to every client that is not sandboxed.
//
// What is kept (core clipboardhistory.h, ticktockrc [Clipboard]): text with
// its HTML, and images under a size cap; never a copy marked secret by a
// password manager (x-kde-passwordManagerHint, as Klipper honours it), the
// primary selection, or a file manager's file list (the maintainer,
// 2026-12-24). In memory only: nothing is written to disk.
//
// Never log or print what was copied: the log says kinds, counts and sizes.

#pragma once

#include <clipboardhistory.h>

#include <QClipboard>
#include <QHash>
#include <QImage>
#include <QMutex>
#include <QObject>
#include <QQuickImageProvider>
#include <QSet>
#include <QTimer>

#include <functional>

class KSystemClipboard;
class QMimeData;

/// Thumbnails of the image entries, for the reel's hub (image://ticktock-clipboard/<id>).
/// In memory; the engine may ask from another thread, so behind a lock.
class ClipboardThumbnails : public QQuickImageProvider
{
public:
    ClipboardThumbnails();
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
    void put(quint64 id, const QImage &thumbnail);
    void drop(quint64 id);
    /// Keeps only these.
    void retain(const QSet<quint64> &ids);
    void clear();

private:
    QMutex m_lock;
    QHash<quint64, QImage> m_images;
};

class ClipboardService : public QObject
{
    Q_OBJECT
public:
    /// The image provider's name in the QML engine.
    static constexpr const char *ImageProvider = "ticktock-clipboard";
    /// The format our own offers carry, so they are not kept again.
    static constexpr const char *OwnFormat = "application/x-ticktock-clipboard-history";

    /// `thumbnails` is owned by the QML engine it is added to (it may be null).
    explicit ClipboardService(ClipboardThumbnails *thumbnails, QObject *parent = nullptr);
    ~ClipboardService() override;

    /// Reads the bounds from ticktockrc [Clipboard] again.
    void reloadSettings();

    const ticktock::homesearch::ClipboardHistory &history() const
    {
        return m_history;
    }
    /// The words of the reel's menus, ages included (at `now`, ms since 1970).
    ticktock::homesearch::ClipboardWords words() const;
    /// The Meta+V reel and an entry's pie, as menu JSON.
    QString reelJson() const;
    QString entryPieJson(quint64 id) const;

    /// Puts the entry on the clipboard and the primary selection, newest
    /// again. Returns false when there is no such entry.
    bool offer(quint64 id, bool plain);
    bool remove(quint64 id);
    void clear();

    /// Pasting into the window that had the keyboard: after the pie's window
    /// is gone, Shift+Insert through KWin's fake input (`sendKeys`), which
    /// pastes the clipboard in Qt, GTK and browsers and the selection in
    /// terminals: both hold the entry. False when fake input is not there.
    bool pasteOnPick() const;
    std::function<bool()> sendKeys;

    /// Test hook: how many copies were seen and not kept, by reason.
    int skippedSecrets() const
    {
        return m_skippedSecrets;
    }
    int skippedFiles() const
    {
        return m_skippedFiles;
    }

Q_SIGNALS:
    /// The history changed: an entry kept, moved up, removed, or all cleared.
    void changed();

private:
    void onChanged(QClipboard::Mode mode);
    void keep(const QMimeData *data);
    void reofferNewest();
    QMimeData *mimeOf(const ticktock::homesearch::ClipboardEntry &entry, bool plain) const;

    KSystemClipboard *m_clipboard = nullptr;
    ClipboardThumbnails *m_thumbnails = nullptr;
    ticktock::homesearch::ClipboardHistory m_history;
    bool m_enabled = true;
    bool m_keepAfterOwnerQuits = true;
    bool m_pasteOnPick = true;
    int m_skippedSecrets = 0;
    int m_skippedFiles = 0;
};

/// Shift+Insert into whatever has the keyboard, through KWin's fake input
/// (org_kde_kwin_fake_input, on a connection of its own). False when the
/// compositor offers none (fakekeys.cpp; a stub where the protocol is not built).
bool sendPasteKeys();
