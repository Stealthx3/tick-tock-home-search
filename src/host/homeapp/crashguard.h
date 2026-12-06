// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The crash-loop guard of Phase 7.2 (integration decision, 2026-12-06): KCrash
// restarts a crash loop forever, so a restarted run records its start time in
// $XDG_RUNTIME_DIR/tick-tock/<app>.crashes, and when 3 restarts fall within 60 s
// it starts without KCrash's AutoRestart flag: the next crash stays down
// (DrKonqi still reports). The file lives in the runtime directory, so it
// survives a restart but not a logout.

#pragma once

#include <QDir>
#include <QFile>
#include <QList>
#include <QString>
#include <QTextStream>

namespace TickTockHome
{
/// Whether this run may arm KCrash's AutoRestart. `restarted` is true when KCrash
/// started this run (KCRASH_AUTO_RESTARTED is set); then `nowSecs` joins the
/// list of restart times in `file`, which keeps only the last `windowSecs`.
inline bool allowAutoRestart(const QString &file, qint64 nowSecs, bool restarted, int maxRestarts = 3, int windowSecs = 60)
{
    QList<qint64> times;
    if (QFile f(file); f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream in(&f);
        while (!in.atEnd()) {
            bool ok = false;
            const qint64 t = in.readLine().trimmed().toLongLong(&ok);
            if (ok && t > nowSecs - windowSecs && t <= nowSecs) {
                times.append(t);
            }
        }
    }
    if (restarted) {
        times.append(nowSecs);
    }
    QDir().mkpath(QFileInfo(file).absolutePath());
    if (QFile f(file); f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        QTextStream out(&f);
        for (qint64 t : std::as_const(times)) {
            out << t << '\n';
        }
    }
    return int(times.size()) < maxRestarts;
}
} // namespace TickTockHome
