// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Tests only: one line in KWin's log for each window it opens, with its kind
// and whether KWin's "Scale" effect grows and fades it in. "scaled" follows
// that effect's own choice (KWin 6, effects/scale/package/contents/code/
// main.js, isScaleWindow) as far as a script can see it: of plasmashell's
// windows only those with a title bar are animated; of the others, a window
// with a title bar is; else a popup, or a window KWin does not manage, is
// not; else an ordinary window or a dialog is. A script sees no decoration
// itself: a window has a title bar where KWin's frame is larger than the
// client's own area.
workspace.windowAdded.connect(function (w) {
    const windowClass = w.resourceName + " " + w.resourceClass;
    const plasmashell = windowClass === "plasmashell plasmashell" || windowClass === "plasmashell org.kde.plasmashell";
    const frame = w.frameGeometry, client = w.clientGeometry;
    const decorated = frame.width !== client.width || frame.height !== client.height;
    const scaled = plasmashell ? decorated : decorated || (!w.popupWindow && w.managed && (w.normalWindow || w.dialog));
    print("tick-tock-kwin-kinds: pid=" + w.pid + " normal=" + w.normalWindow + " dialog=" + w.dialog + " utility=" + w.utility
          + " decorated=" + decorated + " scaled=" + scaled + " class=" + windowClass);
});
