// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The home pie as a menu in the engine's menu model (tick-tock-pie-engine,
// docs/menu-model.md): eight slices clockwise from the top, Apps, Windows,
// Context, Table, Power actions, Settings, Music and Favorites (artbook rule
// 1.5; plan section 5.3), with the Power actions and Favorites rings.
//
// The core only arranges what the host found (installed apps, favorites,
// which power actions this system allows); the host runs the actions. A slice
// whose component does not exist yet stays in its slot, dimmed, with a
// description saying where it comes from (rules 2.28 and 2.30: never leave a
// slice out, or the directions after it would move).

#pragma once

#include <geometry.h>
#include <menu.h>

#include <optional>
#include <set>
#include <string_view>
#include <string>
#include <vector>

namespace ticktock::homesearch
{

/// An installed app, as the host's app database (KService) reports it.
struct App {
    std::string id; ///< Desktop file id without ".desktop", e.g. "org.kde.konsole".
    std::string name;
    std::string icon;
    std::string genericName; ///< Shown as the hub's metadata line (rule 1.3).
    std::vector<std::string> categories; ///< freedesktop.org categories, e.g. "Utility".
};

/// Which power actions this system allows (KDE's session management).
struct PowerCapabilities {
    bool lock = true;
    bool logout = true;
    bool sleep = true;
    bool hibernate = false;
    bool restart = true;
    bool shutdown = true;
};

/// What the host found on this system when the pie is summoned.
struct HomeEnvironment {
    std::vector<App> apps; ///< Every app that should appear in Apps.
    std::vector<std::string> favorites; ///< App ids, in the person's order.
    /// Recently used app ids, most recent first, from Plasma's activity
    /// history (maintainer decision, 2026-11-30: Recent holds apps).
    std::vector<std::string> recentApps;
    bool recentKnown = true; ///< False: this build cannot read the history, so Recent is dimmed.
    std::string fileManager; ///< App id of the default file manager; empty: Files is dimmed.
    PowerCapabilities power;
    std::set<std::string> settingsModules; ///< Installed System Settings modules (KCM ids).
    bool systemSettings = true; ///< System Settings itself is installed.
};

/// Action types the home pie's leaves carry (the host runs them).
namespace actions
{
inline constexpr const char *LaunchApp = "app.launch"; ///< args.app: desktop file id.
inline constexpr const char *ShowTable = "home.table"; ///< Back to the Table (rule 1.5).
inline constexpr const char *OpenSettings = "settings.open"; ///< args.module: a KCM id, or empty for System Settings.
inline constexpr const char *Lock = "power.lock";
inline constexpr const char *Logout = "power.logout";
inline constexpr const char *Sleep = "power.sleep";
inline constexpr const char *Hibernate = "power.hibernate";
inline constexpr const char *Restart = "power.restart";
inline constexpr const char *Shutdown = "power.shutdown";
} // namespace actions

/// How many apps Recent shows: one ring, never a reel (PLACEHOLDER count).
inline constexpr std::size_t RecentAppsShown = 8;

/// Ids of the eight home slices, clockwise from the top (rule 1.5).
inline constexpr const char *HomeSliceIds[8] = {"apps", "windows", "context", "table", "power", "settings", "music", "favorites"};

/// The Apps ring's groups (decision log, "Home pie: Neighbors order").
enum class AppGroup { Internet, Office, Media, Games, Tools };

/// Which Apps group an app falls in, from its freedesktop.org categories.
AppGroup appGroupOf(const App &app);

/// The home pie for this environment. Always valid (pieengine::validate).
pieengine::Menu homeMenu(const HomeEnvironment &env);

/// The leaf at `path` (ids from the root down; the root's own id, "home", may
/// lead) when it can be chosen: every item on the way is enabled and the last
/// is a leaf with an action. Otherwise nullptr: an unknown path, a dimmed
/// item, or a submenu. For org.ticktock.Home's Activate.
const pieengine::MenuItem *choosableLeaf(const pieengine::Menu &menu, const std::vector<std::string> &path);

/// The home pie opened from another component's widget (The Timepiece's
/// clock: rules 4.2, 4.13 to 4.15) as the engine's anchored, hubless fan,
/// apex at the widget. `side` names which way the fan opens from its apex:
/// "top", "bottom", "left" or "right" give a half circle (EdgeFan), "top-left",
/// "top-right", "bottom-left" or "bottom-right" a quarter fan (CornerFan).
/// The fan is hubless (the widget takes the hub's place) with the engine's
/// dead zone. Anything else gives nothing.
std::optional<pieengine::Anchor> fanToward(std::string_view side);

} // namespace ticktock::homesearch
