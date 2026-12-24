// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Meta belongs to the home pie while tick-tock-home runs (artbook rule 1.2),
// and Meta+T to the Table slice's quick-select (plate p. 58), and Meta+V to
// the clipboard reel (Klipper's "Show Clipboard Items at Mouse Position" in Plasma). In a Plasma
// account other actions hold them: plasmashell's "Activate Application
// Launcher" (Meta and Alt+F1) and KWin's "Edit Tiles" (Meta+T). kglobalaccel
// keeps every component's live shortcuts in the person's own
// ~/.config/kglobalshortcutsrc, which outranks the Tick-Tock session's
// defaults, so the session cannot free them by configuration (docs/status.md).
//
// So tick-tock-home takes them over kglobalaccel's D-Bus API when it starts:
// it removes Meta and Meta+T from whatever action holds them, gives Meta to
// its own KWin script's shortcut, and writes down what it took in
// ticktockrc [Home][TakenShortcuts]. On exit it gives everything back and
// leaves its own shortcut empty, so a plain Plasma session on the same account
// finds Meta on its launcher again. If it could not give them back (a crash,
// or KWin gone first at logout), `tick-tock-home --give-back-shortcuts`, run
// at the start of a plain Plasma session (its autostart entry), does it.

#pragma once

#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QTimer>

class ShortcutOwner : public QObject
{
    Q_OBJECT
public:
    explicit ShortcutOwner(QObject *parent = nullptr);

    /// Takes Meta and Meta+T. Safe to call again (for example when
    /// plasmashell starts after tick-tock-home): what is already taken stays
    /// written down once.
    void takeOver();
    /// Gives back everything written down, and empties our own shortcut.
    /// Returns false when kglobalaccel could not be reached (the record stays).
    bool giveBack();
    /// Whether something taken is written down and not given back yet.
    static bool hasRecord();

    /// While a pie is open it holds all input (rule 1.11), so its quick-selects
    /// (Meta+P and the others) reach it rather than the desktop's own global
    /// shortcuts (KScreen's Meta+P, KWin's Meta+W, ...): kglobalaccel's
    /// blockGlobalShortcuts while open. That blocks Meta too: the KWin
    /// script's shortcut does not fire, and Meta comes to the pie's window as
    /// a plain key, where tick-tock-home sees a tap and closes the pie
    /// (HomeHost::eventFilter; the maintainer's decision of 2026-12-07).
    void blockGlobalShortcuts(bool block);
    /// Whether global shortcuts are blocked now (for tests: the D-Bus
    /// property ShortcutsBlocked).
    bool blocked() const
    {
        return m_blocked;
    }
    /// Blocks while `pie` (a PieController) is open. Safety: after a minute
    /// with no input to it or to `search` (the overlay's controller), they
    /// are unblocked, and blocked again at the next input
    /// (TICKTOCK_HOME_BLOCK_TIMEOUT_MS sets the minute, for tests).
    void watchPie(QObject *pie, QObject *search);

public Q_SLOTS:
    /// Input to the pie or the overlay (their changed() signals).
    void pieChanged();

    /// For tests: "<component>/<action>=<key>,<key>" lines of the actions
    /// that hold Meta or Meta+T and of our own.
    QString describe() const;

    /// The key code kglobalaccel uses for a key sequence ("Meta", "Meta+T").
    static int keyCode(const QString &sequence);

private:
    bool available() const;
    bool m_blocked = false;
    QPointer<QObject> m_pie;
    QTimer m_idle;
};
