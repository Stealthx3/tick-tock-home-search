// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Before the shell's one settings file (the maintainer's decision 18 of
// 2026-12-01), tick-tock-home kept its own ~/.config/tick-tock-homerc:
// [Favorites] Apps= and the [TakenShortcuts] record (shortcutowner.h). The
// first run that finds that file moves both into ticktockrc [Home]
// (homesettings.kcfg) and renames it tick-tock-homerc.migrated, so it happens
// once. What ticktockrc already holds wins: favorites set there are kept, and
// a record of the same action gets the old record's keys added to it.
#pragma once

namespace TickTockHome
{
// Returns true when it found the old file and moved it.
bool migrateOldSettings();
}
