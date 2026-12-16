// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Whatever is playing, for the home pie's Music slice and its control
// (tick-tock-controls, docs/media-player.md). A file of its own: Home.qml
// loads without it where the controls' desktop module is missing.

import QtQuick
import org.ticktock.controls.desktop

Item {
    property alias source: source
    property alias volume: volume
    MediaPlayerSource { id: source }
    MediaVolume { id: volume; source: source }
}
