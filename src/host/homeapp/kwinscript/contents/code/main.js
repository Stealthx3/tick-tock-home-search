// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A KWin script (not a compiled plugin): Meta, tapped alone, opens the home
// pie where the pointer is at that moment (artbook rule 1.2), as
// tick-tock-input's first test showed (its docs/status.md).
//
// With another Tick-Tock pie open (a context pie, the Table's), Meta is that
// pie's to close (tick-tock-input's matrix version 11, HS-18): its surface
// turns the tap into dismiss, and home does not open behind it (LW-74; the
// same guard as tick-tock-input's IN-6). The open pie owns
// org.ticktock.ActivePie; when that is the home pie itself, home is told,
// and closes it.
//
// PLACEHOLDER: who owns Meta in a full Tick-Tock session is open
// (docs/status.md, Open points). It replaces the first test's script, which
// registers Meta too; enable one of them.
function summon(p) {
    callDBus("org.ticktock.Home", "/Home", "org.ticktock.Home", "SummonAt", p.x, p.y);
}

function ownerOf(name, then) {
    callDBus("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "GetNameOwner", name, then);
}

registerShortcut("tick-tock-home", "Tick-Tock: open the home pie", "Meta", function () {
    const p = workspace.cursorPos;
    callDBus("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "NameHasOwner", "org.ticktock.ActivePie", function (open) {
        if (!open) {
            summon(p);
            return;
        }
        ownerOf("org.ticktock.ActivePie", function (pie) {
            ownerOf("org.ticktock.Home", function (home) {
                if (pie === home) {
                    summon(p); // the home pie is the open one: it closes (HS-18)
                }
            });
        });
    });
});
