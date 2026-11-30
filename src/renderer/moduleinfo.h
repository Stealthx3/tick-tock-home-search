// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// The org.ticktock.homesearch QML module's version information: the core's version,
// which shows the renderer-to-core direction. The module's other types are
// SearchController and SearchOverlay.

#pragma once

#include <QObject>
#include <QString>
#include <qqmlregistration.h>

class ModuleInfo : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QString coreVersion READ coreVersion CONSTANT)

public:
    using QObject::QObject;
    QString coreVersion() const;
};
