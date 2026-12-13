// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Plasma's launcher favorites (Kickoff, Kicker and Application Dashboard
// share them), read and written as those launchers do
// (plasma-workspace, applets/kicker/kastatsfavoritesmodel.cpp):
//
// - Which apps: resources linked in KActivities to the agent
//   "org.kde.plasma.favorites.applications", for the current activity or
//   globally (":global"). An app is "applications:<desktop id>.desktop";
//   "preferred://browser" is the default web browser.
// - In which order: each launcher saves its order in kactivitymanagerd-statsrc,
//   [Favorites-<client>-<activity>] and [Favorites-<client>-global] ordering=,
//   where <client> is "org.kde.plasma.kickoff.favorites.instance-<n>" and so on.
//   Tick-Tock is no launcher instance, so it reads the order of the launcher
//   whose order holds most of the favorites, and keeps its own
//   [Favorites-org.ticktock.home-...] beside them.
// - Adding links the app globally, removing unlinks it from every activity,
//   both through kactivitymanagerd, as Kickoff's "Add to Favorites" does.
#pragma once

#include <KConfig>
#include <KService>

#include <QList>
#include <QString>
#include <QStringList>

#include <functional>

namespace ticktock::homesearch
{

/// The KActivities agent Plasma's launchers link favorite apps to.
QString plasmaFavoritesAgent();

/// Tick-Tock's own client name in kactivitymanagerd-statsrc.
QString tickTockFavoritesClient();

/// Whether this build reads the favorites (PlasmaActivitiesStats was found).
bool plasmaFavoritesReadable();

/// kactivitymanagerd's current activity; empty when it is not running.
QString currentActivity();

/// The resources linked to the favorites agent for `activity` (if not empty)
/// or globally, as stored and unordered. Empty when nothing is linked, the
/// database does not exist yet, or the build cannot read it.
QStringList linkedFavoriteResources(const QString &activity);

/// A stored favorite as the launchers compare them: an old scheme-less
/// "org.kde.konsole.desktop" is "applications:org.kde.konsole.desktop".
QString normalizedFavorite(const QString &resource);

/// The resource Plasma stores an app id ("org.kde.konsole") as.
QString favoriteResourceOf(const QString &appId);

/// One launcher's saved order: its activity's order, then its global one.
struct FavoritesOrdering {
    QString client;
    int instance = -1; ///< The launcher instance's number; -1 for Tick-Tock's own.
    QStringList order; ///< Normalized resources.
};

/// The orders saved in `statsrc` for `activity`: each launcher instance
/// (".favorites.instance-<n>") and Tick-Tock's own, once.
QList<FavoritesOrdering> favoritesOrderings(const KConfig &statsrc, const QString &activity);

/// `linked` (normalized) in the order of the saved ordering that holds most of
/// them, on a tie the highest launcher instance; what that order does not
/// hold follows by name, as Kickoff sorts it. `client` receives the chosen
/// order's client (empty when none held any).
QStringList orderFavorites(const QStringList &linked, const QList<FavoritesOrdering> &orderings, QString *client = nullptr);

/// The default web browser, as Kickoff resolves "preferred://browser": the
/// preferred handler of x-scheme-handler/http.
KService::Ptr defaultBrowser();

/// The installed apps' ids for `resources`, once each, in order:
/// "applications:x.desktop" (an action's "?action=..." is its app), and
/// "preferred://..." as `browser` gives it (defaultBrowser() unless a test
/// passes its own).
QStringList favoriteAppIds(const QStringList &resources, const std::function<KService::Ptr()> &browser = defaultBrowser);

/// Saves `resources` as the order of `client` (when it is a launcher's) and of
/// Tick-Tock's own, for `activity` and global, as Kickoff saves its order.
void saveFavoritesOrder(KConfig &statsrc, const QStringList &resources, const QString &activity, const QString &client);

/// Links `resource` to the favorites agent globally (`on`), or unlinks it from
/// every activity, through kactivitymanagerd; waits for its answer. False
/// when kactivitymanagerd did not answer.
bool linkFavorite(const QString &resource, bool on);

} // namespace ticktock::homesearch
