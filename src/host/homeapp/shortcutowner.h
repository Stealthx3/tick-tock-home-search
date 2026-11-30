// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Meta belongs to the home pie while tick-tock-home runs (artbook rule 1.2),
// and Meta+T to the Table slice's quick-select (plate p. 58). In a Plasma
// account other actions hold them: plasmashell's "Activate Application
// Launcher" (Meta and Alt+F1) and KWin's "Edit Tiles" (Meta+T). kglobalaccel
// keeps every component's live shortcuts in the person's own
// ~/.config/kglobalshortcutsrc, which outranks the Tick-Tock session's
// defaults, so the session cannot free them by configuration (docs/status.md).
//
// So tick-tock-home takes them over kglobalaccel's D-Bus API when it starts:
// it removes Meta and Meta+T from whatever action holds them, gives Meta to
// its own KWin script's shortcut, and writes down what it took in
// tick-tock-homerc [TakenShortcuts]. On exit it gives everything back and
// leaves its own shortcut empty, so a plain Plasma session on the same account
// finds Meta on its launcher again. If it could not give them back (a crash,
// or KWin gone first at logout), `tick-tock-home --give-back-shortcuts`, run
// at the start of a plain Plasma session (its autostart entry), does it.

#pragma once

#include <QObject>
#include <QStringList>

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
    /// blockGlobalShortcuts while open. Meta itself is not affected.
    void blockGlobalShortcuts(bool block);

public Q_SLOTS:
    /// Connected to the PieController's changed(): blocks while it is open.
    void pieChanged();

    /// For tests: "<component>/<action>=<key>,<key>" lines of the actions
    /// that hold Meta or Meta+T and of our own.
    QString describe() const;

    /// The key code kglobalaccel uses for a key sequence ("Meta", "Meta+T").
    static int keyCode(const QString &sequence);

private:
    bool available() const;
    bool m_blocked = false;
};
