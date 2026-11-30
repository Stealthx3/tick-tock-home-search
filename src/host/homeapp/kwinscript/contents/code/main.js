// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A KWin script (not a compiled plugin): Meta, tapped alone, opens the home
// pie where the pointer is at that moment (artbook rule 1.2), as
// tick-tock-input's first test showed (its docs/status.md).
//
// PLACEHOLDER: who owns Meta in a full Tick-Tock session is open
// (docs/status.md, Open points). It replaces the first test's script, which
// registers Meta too; enable one of them.
registerShortcut("tick-tock-home", "Tick-Tock: open the home pie", "Meta", function () {
    const p = workspace.cursorPos;
    callDBus("org.ticktock.Home", "/Home", "org.ticktock.Home", "SummonAt", p.x, p.y);
});
