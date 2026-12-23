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
    /// The top-level folder of KDE's application menu the app is filed under
    /// ("Internet", "Multimedia", or a folder the person made in kmenuedit);
    /// empty for an app at the menu's top or not read from the menu. Its ring
    /// in Apps follows this folder, so the menu's own filing (and kmenuedit's
    /// moves) decide it; an unknown folder falls back to `categories`.
    std::string menuFolder;
    bool operator==(const App &) const = default;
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
    /// The window overview is available (tick-tock-windows' org.ticktock.Windows
    /// is on the bus); otherwise Windows is dimmed in its slot.
    bool windowOverview = false;
    /// The context pies are available (tick-tock-context-pies'
    /// org.ticktock.ContextPies is on the bus); otherwise Context is dimmed.
    bool contextPies = false;
    /// Music: a media player is open (tick-tock-controls' MediaPlayerSource,
    /// `available`), so the slice is the music control.
    bool musicPlayer = false;
    std::string musicPlayerName; ///< Its name, for a host that cannot show the control.
    /// Without one: the name of the default music app, which the slice then
    /// starts (`defaultAppName`); empty: no installed app plays audio, and
    /// the slice is dimmed (rule 2.28).
    std::string musicApp;
    std::string fileManager; ///< App id of the default file manager; empty: Files is dimmed.
    PowerCapabilities power;
    std::set<std::string> settingsModules; ///< Installed System Settings modules (KCM ids).
    bool systemSettings = true; ///< System Settings itself is installed.
    /// The person's arrangement of the home slices, ticktockrc [Layouts] home
    /// (tick-tock-themes, docs/pie-layouts.md): "item:<slice id>",
    /// "app:<desktop id>", "folder:<URL>" or "empty", clockwise from the top.
    /// Empty: the built-in default.
    std::vector<std::string> layout;
};

/// Action types the home pie's leaves carry (the host runs them).
namespace actions
{
/// args.app: desktop file id; args.action, optional: one of its desktop
/// actions ([Desktop Action <name>]), run in its place.
inline constexpr const char *LaunchApp = "app.launch";
inline constexpr const char *OpenFolder = "folder.open"; ///< args.url (a folder slice of the person's layout).
inline constexpr const char *ShowTable = "home.table"; ///< Back to the Table (rule 1.5).
/// The window overview (rule 5.15): tick-tock-windows' ShowOverview("home").
inline constexpr const char *ShowWindowOverview = "windows.overview";
/// Context (rule 1.5): the context pie of what is under the pointer, focus or
/// finger where the home pie was, in its place: tick-tock-context-pies'
/// ShowContextAt(x, y, input).
inline constexpr const char *ShowContext = "home.context";
/// Music with no player open: starts the default music app. The pie stays
/// open until it has started, or says that it did not.
inline constexpr const char *OpenMusicApp = "music.open";
/// Music in another component's fan while a player is open: its window.
inline constexpr const char *OpenMusicPlayer = "music.player";
inline constexpr const char *OpenSettings = "settings.open"; ///< args.module: a KCM id, or empty for System Settings.
/// Settings ▸ Input: the System Settings page for the input in use, decided
/// when it runs (inputSettingsModule).
inline constexpr const char *OpenInputSettings = "settings.input";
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
/// The icon of an app that has none of its own.
inline constexpr const char *GenericAppIcon = "application-x-executable";

inline constexpr const char *HomeSliceIds[8] = {"apps", "windows", "context", "table", "power", "settings", "music", "favorites"};

/// The Apps ring's groups (decision log, "Home pie: Neighbors order").
/// None: in All apps only (a settings app, which the Settings slice has).
enum class AppGroup { Internet, Office, Media, Games, Tools, None };

/// Which Apps group an app falls in, by its desktop entry's main category
/// (the first freedesktop.org main category it lists; artbook 5.13, rule
/// 1.5): Network to Internet; Office, Education and Science to Office;
/// AudioVideo, Audio, Video, Graphics to Media; Game to Games; Settings to
/// none (LW-54); anything else to Tools. The file manager is in no group
/// either: it is the Files slice.
AppGroup appGroupOf(const App &app);

/// The Music slice in its three states (HomeEnvironment::musicPlayer,
/// musicApp). Its id, label, icon and shortcut are the same in each, so a
/// host can change the open pie's slice in place.
pieengine::MenuItem musicSlice(const HomeEnvironment &env);

/// `menu` for a component that draws the home fan itself and only runs its
/// leaves here (Menu and Activate on D-Bus): it has no player for the music
/// control and would not end an action that stays. Music is then a plain
/// action: the open player's window, or the default music app.
pieengine::Menu menuForOthers(pieengine::Menu menu, const HomeEnvironment &env);

/// The System Settings page for each input (artbook 5.13, rule 1.5: Settings
/// ▸ Input opens the page for the input in use), by the input matrix's input
/// names (tick-tock-input, docs/matrix-data.md), in the order they are
/// offered when the input in use has no page here.
inline constexpr const char *InputSettingsModules[][2] = {
    {"mouse", "kcm_mouse"},
    {"touchpad", "kcm_touchpad"},
    {"keyboard", "kcm_keyboard"},
    {"game-controller", "kcm_gamecontroller"},
    {"pen", "kcm_tablet"}, // Drawing Tablet
    {"touch-screen", "kcm_touchscreen"},
};

/// The page Settings ▸ Input opens for `input` (an input matrix name, such as
/// "touchpad") among the installed modules: its own page, or else the first
/// installed one of InputSettingsModules; empty when none is installed.
std::string inputSettingsModule(const std::string &input, const std::set<std::string> &installed);

/// The home pie for this environment, arranged as env.layout says. An entry
/// it cannot place (unknown, repeated or "empty") is a gap that keeps its
/// angle; slots past the eighth are cut. A layout with no slice, or without
/// the fixed Power actions and Settings, gives the default. Always valid (pieengine::validate).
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
