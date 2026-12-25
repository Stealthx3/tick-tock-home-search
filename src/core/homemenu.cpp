// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "homemenu.h"
#include "textfold.h"

#include <algorithm>
#include <cctype>
#include <map>

using ticktock::pieengine::Action;
using ticktock::pieengine::Menu;
using ticktock::pieengine::MenuItem;

namespace ticktock::homesearch
{

namespace
{

MenuItem leaf(std::string id, std::string label, std::string icon, std::string type, std::map<std::string, std::string> args = {})
{
    MenuItem item;
    item.id = std::move(id);
    item.label = std::move(label);
    item.icon = std::move(icon);
    item.action = Action{std::move(type), std::move(args)};
    return item;
}

// A slot whose component or data is missing: it keeps its place, dimmed, and
// its description says why (rules 2.28 and 2.30).
MenuItem dimmed(std::string id, std::string label, std::string icon, std::string why)
{
    MenuItem item;
    item.id = std::move(id);
    item.label = std::move(label);
    item.icon = std::move(icon);
    item.description = std::move(why);
    item.enabled = false;
    return item;
}

MenuItem appItem(const App &app)
{
    // Every app item has an icon: the A to Z reel shows it in the hub.
    MenuItem item = leaf("app:" + app.id, app.name.empty() ? app.id : app.name, app.icon.empty() ? GenericAppIcon : app.icon, actions::LaunchApp,
                         {{"app", app.id}});
    item.description = app.genericName;
    item.kind = "app"; // the hub previews its icon while aimed (rule 1.3)
    return item;
}

// A submenu of apps; without apps it is a dimmed leaf in its slot.
MenuItem appsSubmenu(std::string id, std::string label, std::string icon, const std::vector<const App *> &apps, std::string emptyWhy)
{
    if (apps.empty()) {
        return dimmed(std::move(id), std::move(label), std::move(icon), std::move(emptyWhy));
    }
    MenuItem item;
    item.id = std::move(id);
    item.label = std::move(label);
    item.icon = std::move(icon);
    std::set<std::string> seen;
    for (const App *app : apps) {
        if (seen.insert(app->id).second) {
            item.items.push_back(appItem(*app));
        }
    }
    return item;
}

// A to Z as a reader expects it: "Écran" among the e's, not after "z"
// (HS-11); names equal but for accents keep a fixed order.
bool byName(const App *a, const App *b)
{
    const std::string ka = sortKey(a->name);
    const std::string kb = sortKey(b->name);
    return ka != kb ? ka < kb : foldCase(a->name) < foldCase(b->name);
}

// Recent: recently used apps, most recent first, clockwise from the top
// (maintainer decision, 2026-11-30). Apps no longer installed are left out;
// at most one ring of them (RecentAppsShown).
MenuItem recentSubmenu(const HomeEnvironment &env)
{
    if (!env.recentKnown) {
        return dimmed("recent", "Recent", "tt-recent", "This build cannot read the activity history");
    }
    std::map<std::string, const App *> byId;
    for (const App &a : env.apps) {
        byId.emplace(a.id, &a);
    }
    std::vector<const App *> recent;
    std::set<std::string> seen;
    for (const std::string &id : env.recentApps) {
        if (recent.size() >= RecentAppsShown) {
            break;
        }
        if (auto it = byId.find(id); it != byId.end() && seen.insert(id).second) {
            recent.push_back(it->second);
        }
    }
    return appsSubmenu("recent", "Recent", "tt-recent", recent, "No apps used yet");
}

MenuItem appsSlice(const HomeEnvironment &env)
{
    MenuItem apps;
    apps.id = "apps";
    apps.label = "Apps";
    apps.icon = "tt-apps"; // tt-*: the artbook's icons from tick-tock-themes (its docs/icons.md); others stay system icons
    apps.shortcut = "Meta+A"; // GUESS: Meta for shell slices (matrix open point); only Meta+T for Table is drawn (plate p. 58)

    std::vector<const App *> all;
    for (const App &a : env.apps) {
        all.push_back(&a);
    }
    std::sort(all.begin(), all.end(), byName);

    std::map<AppGroup, std::vector<const App *>> groups;
    for (const App *a : all) {
        // The file manager is the Files slice, not one more tool (LW-54).
        if (a->id != env.fileManager) {
            groups[appGroupOf(*a)].push_back(a);
        }
    }

    // Recent, All apps, Files, Internet, Office, Media, Games, Tools (decision
    // log, "Home pie: Neighbors order"; handheld plate p. 154). Every slice
    // draws its glyph from the artbook's icon set (edition 5.17, p. 18,
    // "Apps"; tick-tock-themes docs/icons.md): All apps is the Apps grid,
    // Internet the globe, Media the play mark, Games the gamepad.
    apps.items.push_back(recentSubmenu(env));
    // More than eight apps: an A to Z reel (rule 2.21); until tick-tock-controls
    // has the reel, the engine shows the level as a plain list.
    apps.items.push_back(appsSubmenu("all", "All apps", "tt-apps", all, "No apps are installed"));
    if (!env.fileManager.empty()) {
        // Files lives in Apps (rule 1.5); interpretation: it opens the default file manager.
        MenuItem files = leaf("files", "Files", "tt-files", actions::LaunchApp, {{"app", env.fileManager}});
        apps.items.push_back(std::move(files));
    } else {
        apps.items.push_back(dimmed("files", "Files", "tt-files", "No file manager is installed"));
    }
    apps.items.push_back(appsSubmenu("internet", "Internet", "tt-web", groups[AppGroup::Internet], "No Internet apps are installed"));
    apps.items.push_back(appsSubmenu("office", "Office", "tt-office", groups[AppGroup::Office], "No office apps are installed"));
    apps.items.push_back(appsSubmenu("media", "Media", "tt-play", groups[AppGroup::Media], "No media apps are installed"));
    apps.items.push_back(appsSubmenu("games", "Games", "tt-gamepad", groups[AppGroup::Games], "No games are installed"));
    MenuItem tools = appsSubmenu("tools", "Tools", "tt-tools", groups[AppGroup::Tools], "No tools are installed");
    // Capture first in Tools (the Timepiece's missing tools, line 16; the
    // maintainer approved 2026-12-22): Spectacle's own desktop actions, as
    // GNOME's quick settings and macOS's Control Center offer a screenshot.
    // Only where Spectacle is installed. PLACEHOLDER wording.
    const auto spectacle = std::find_if(env.apps.cbegin(), env.apps.cend(), [](const App &a) {
        return a.id == "org.kde.spectacle";
    });
    if (spectacle != env.apps.cend() && tools.enabled) {
        MenuItem capture;
        capture.id = "capture";
        capture.label = "Capture";
        capture.icon = "tt-screenshot";
        const auto shot = [](std::string id, std::string label, std::string icon, std::string action) {
            return leaf(std::move(id), std::move(label), std::move(icon), actions::LaunchApp, {{"app", "org.kde.spectacle"}, {"action", std::move(action)}});
        };
        capture.items.push_back(shot("capture-region", "Region", "tt-screenshot", "RectangularRegionScreenShot"));
        capture.items.push_back(shot("capture-window", "Window", "tt-windows", "ActiveWindowScreenShot"));
        capture.items.push_back(shot("capture-screen", "Screen", "tt-desktop", "FullScreenScreenShot"));
        capture.items.push_back(shot("record-region", "Record region", "tt-record", "RecordRegion"));
        capture.items.push_back(shot("record-screen", "Record screen", "tt-record", "RecordScreen"));
        tools.items.insert(tools.items.begin(), std::move(capture));
    }
    apps.items.push_back(std::move(tools));
    return apps;
}

MenuItem powerSlice(const PowerCapabilities &can)
{
    MenuItem power;
    power.id = "power";
    power.label = "Power actions";
    power.icon = "tt-power";
    power.shortcut = "Meta+P"; // GUESS (see Apps)
    // Lock, log out, sleep, restart and shut down (rule 1.5), with Hibernate
    // after Sleep as the default icon set draws it (artbook p. 16; the case
    // study's "the sleep modes"). Order clockwise from the top: the icon set's
    // order (interpretation; no plate draws the ring). The icons are the icon
    // set's (edition 5.17, p. 18, "Power actions"; Shut down is the power mark).
    struct Entry {
        const char *id, *label, *icon, *type;
        bool allowed;
    };
    const Entry entries[] = {
        {"lock", "Lock", "tt-lockscreen", actions::Lock, can.lock},
        {"logout", "Log out", "tt-logout", actions::Logout, can.logout},
        {"sleep", "Sleep", "tt-sleep", actions::Sleep, can.sleep},
        {"hibernate", "Hibernate", "tt-hibernate", actions::Hibernate, can.hibernate},
        {"restart", "Restart", "tt-restart", actions::Restart, can.restart},
        {"shutdown", "Shut down", "tt-power", actions::Shutdown, can.shutdown},
    };
    for (const Entry &e : entries) {
        if (e.allowed) {
            power.items.push_back(leaf(e.id, e.label, e.icon, e.type));
        } else {
            power.items.push_back(dimmed(e.id, e.label, e.icon, "Not available on this system"));
        }
    }
    return power;
}

MenuItem settingsSlice(const HomeEnvironment &env)
{
    MenuItem settings;
    settings.id = "settings";
    settings.label = "Settings";
    settings.icon = "tt-settings";
    settings.shortcut = "Meta+S"; // GUESS (see Apps)
    // Network, Display, Sound, Appearance, Input and All settings
    // (decision log, "Home pie: Neighbors order"; Bluetooth removed here by
    // the maintainer, 2026-12-04: it stays in The Timepiece and System
    // Settings). The dimmed Shell slice went on 2026-12-25: Tick-Tock's own
    // pages now sit in Plasma's categories (tick-tock-themes
    // docs/settings-map.md), reached through All settings.
    // PLACEHOLDER: each opens its System Settings page. Whether some become
    // controls inside the pie (the controls thread) is open. The icons are the
    // icon set's (edition 5.17, p. 18, "Settings").
    struct Entry {
        const char *id, *label, *icon, *module;
    };
    const Entry entries[] = {
        {"network", "Network", "tt-wifi", "kcm_networkmanagement"},
        {"display", "Display", "tt-tv", "kcm_kscreen"},
        {"sound", "Sound", "tt-volume", "kcm_pulseaudio"},
        {"appearance", "Appearance", "tt-brush", "kcm_lookandfeel"},
    };
    for (const Entry &e : entries) {
        if (env.systemSettings && env.settingsModules.count(e.module)) {
            settings.items.push_back(leaf(e.id, e.label, e.icon, actions::OpenSettings, {{"module", e.module}}));
        } else {
            settings.items.push_back(dimmed(e.id, e.label, e.icon, "This settings page is not installed"));
        }
    }
    // Input: the page for the input in use, decided when it runs (artbook
    // 5.13, rule 1.5).
    if (env.systemSettings && !inputSettingsModule("", env.settingsModules).empty()) {
        settings.items.push_back(leaf("input", "Input", "tt-keyboard", actions::OpenInputSettings));
    } else {
        settings.items.push_back(dimmed("input", "Input", "tt-keyboard", "No input settings pages are installed"));
    }
    if (env.systemSettings) {
        settings.items.push_back(leaf("all", "All settings", "tt-settings", actions::OpenSettings, {{"module", ""}}));
    } else {
        settings.items.push_back(dimmed("all", "All settings", "tt-settings", "System Settings is not installed"));
    }
    return settings;
}

MenuItem favoritesSlice(const HomeEnvironment &env)
{
    std::map<std::string, const App *> byId;
    for (const App &a : env.apps) {
        byId.emplace(a.id, &a);
    }
    MenuItem favorites;
    favorites.id = "favorites";
    favorites.label = "Favorites";
    favorites.icon = "tt-favorite";
    favorites.shortcut = "Meta+F"; // GUESS (see Apps)
    std::set<std::string> seen;
    for (const std::string &id : env.favorites) {
        if (id.empty() || !seen.insert(id).second) {
            continue;
        }
        if (auto it = byId.find(id); it != byId.end()) {
            favorites.items.push_back(appItem(*it->second));
        } else {
            // A pinned app that is gone keeps its place, dimmed (rule 2.31).
            favorites.items.push_back(dimmed("app:" + id, id, GenericAppIcon, "Not installed"));
            favorites.items.back().kind = "app";
        }
    }
    if (favorites.items.empty()) {
        favorites.enabled = false;
        favorites.description = "No favorites yet";
    }
    return favorites;
}

// The last segment of a folder's URL, percent-decoded: its slice's name.
std::string folderName(std::string_view url)
{
    while (url.size() > 1 && url.back() == '/') {
        url.remove_suffix(1);
    }
    const std::string_view last = url.substr(url.rfind('/') + 1);
    auto hex = [](char c) {
        return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
    };
    std::string out;
    for (std::size_t i = 0; i < last.size(); ++i) {
        if (last[i] == '%' && i + 2 < last.size() && hex(last[i + 1]) >= 0 && hex(last[i + 2]) >= 0) {
            out += char(hex(last[i + 1]) * 16 + hex(last[i + 2]));
            i += 2;
        } else {
            out += last[i];
        }
    }
    return out.empty() || out.back() == ':' ? std::string(url) : out;
}

// The default slices put where env.layout says.
void arrange(std::vector<MenuItem> &slices, const HomeEnvironment &env)
{
    std::map<std::string, const App *> apps;
    for (const App &a : env.apps) {
        apps.emplace(a.id, &a);
    }
    std::vector<MenuItem> out;
    std::set<std::string> placed;
    bool any = false;
    for (std::size_t i = 0; i < env.layout.size() && i < std::size(HomeSliceIds); ++i) {
        const std::string &entry = env.layout[i];
        const std::size_t colon = entry.find(':');
        const std::string kind = entry.substr(0, colon);
        std::string value = colon == std::string::npos ? std::string() : entry.substr(colon + 1);
        MenuItem item;
        item.id = "gap-" + std::to_string(i);
        item.gap = true;
        if (kind == "app" && value.ends_with(".desktop")) {
            value.resize(value.size() - 8);
        }
        if (!value.empty() && !placed.count(kind + ':' + value)) {
            if (kind == "item") {
                for (const MenuItem &s : slices) {
                    if (s.id == value) {
                        item = s;
                    }
                }
            } else if (kind == "app") {
                const auto it = apps.find(value);
                // A pinned app that is gone keeps its place, dimmed (rule 2.31).
                item = it != apps.end() ? appItem(*it->second) : dimmed("app:" + value, value, GenericAppIcon, "Not installed");
                item.kind = "app";
            } else if (kind == "folder") {
                const std::string url = value.front() == '/' ? "file://" + value : value;
                item = leaf("folder:" + url, folderName(url), "folder", actions::OpenFolder, {{"url", url}});
            }
        }
        if (!item.gap) {
            placed.insert(kind + ':' + value);
            any = true;
        }
        out.push_back(std::move(item));
    }
    if (any && placed.count("item:power") && placed.count("item:settings")) {
        slices = std::move(out);
    }
}

} // namespace

AppGroup appGroupOf(const App &app)
{
    // Filed in KDE's menu: its top-level folder decides (the folder names of
    // Plasma's plasma-applications.menu; the rings are the decision log's).
    if (!app.menuFolder.empty()) {
        static const std::map<std::string, AppGroup> byFolder = {
            {"internet", AppGroup::Internet},
            {"office", AppGroup::Office},
            {"education", AppGroup::Office},
            {"science", AppGroup::Office},
            {"multimedia", AppGroup::Media},
            {"graphics", AppGroup::Media},
            {"games", AppGroup::Games},
            {"settingsmenu", AppGroup::None}, // the Settings slice has them (LW-54)
            {"settings", AppGroup::None},
            {"development", AppGroup::Tools},
            {"system", AppGroup::Tools},
            {"utilities", AppGroup::Tools},
            {"help", AppGroup::Tools},
        };
        std::string folder;
        for (const char c : app.menuFolder) {
            folder += char(std::tolower(static_cast<unsigned char>(c)));
        }
        if (auto it = byFolder.find(folder); it != byFolder.end()) {
            return it->second;
        }
        // A folder of the person's own (kmenuedit): by the app's categories.
    }
    // The desktop entry's main category: the first of the freedesktop.org
    // main categories it lists (Menu specification, appendix A). Additional
    // categories (TextEditor, WebBrowser, ...) do not count.
    static const std::set<std::string> mainCategories = {"AudioVideo", "Audio", "Video", "Development", "Education", "Game", "Graphics",
                                                         "Network", "Office", "Science", "Settings", "System", "Utility"};
    for (const std::string &c : app.categories) {
        if (!mainCategories.count(c)) {
            continue;
        }
        if (c == "Network") {
            return AppGroup::Internet;
        }
        if (c == "Office" || c == "Education" || c == "Science") {
            return AppGroup::Office;
        }
        if (c == "Settings") {
            return AppGroup::None; // the Settings slice has them (LW-54)
        }
        if (c == "AudioVideo" || c == "Audio" || c == "Video" || c == "Graphics") {
            return AppGroup::Media;
        }
        if (c == "Game") {
            return AppGroup::Games;
        }
        return AppGroup::Tools;
    }
    return AppGroup::Tools; // no main category
}

MenuItem musicSlice(const HomeEnvironment &env)
{
    MenuItem music;
    if (env.musicPlayer) {
        // The music control (the maintainer, 2026-12-16).
        music.id = "music";
        music.label = "Music";
        music.icon = "tt-music";
        music.control.type = pieengine::ControlType::Music;
    } else if (!env.musicApp.empty()) {
        music = leaf("music", "Music", "tt-music", actions::OpenMusicApp);
        music.description = "Open " + env.musicApp; // the hub's line while it is aimed
        music.action.stays = true; // should it not start, the hub says so
    } else {
        music = dimmed("music", "Music", "tt-music", "No music app"); // as much as the hub has room for
        music.accessibleDescription = "No music app installed";
    }
    music.shortcut = "Meta+M"; // GUESS (see Apps)
    return music;
}

Menu menuForOthers(Menu menu, const HomeEnvironment &env)
{
    for (MenuItem &item : menu.root.items) {
        if (item.id != "music") {
            continue;
        }
        if (item.isControl()) {
            item.control = {};
            item.action.type = actions::OpenMusicPlayer;
            item.description = "Open " + (env.musicPlayerName.empty() ? std::string("the player") : env.musicPlayerName);
        }
        item.action.stays = false;
    }
    return menu;
}

Menu homeMenu(const HomeEnvironment &env)
{
    Menu menu;
    menu.root.id = "home";
    menu.root.label = "Home";

    MenuItem &root = menu.root;
    root.items.push_back(appsSlice(env));

    // Windows opens the window overview (rule 5.15), which tick-tock-windows
    // provides; dimmed in its slot while it is not running.
    MenuItem windows = env.windowOverview ? leaf("windows", "Windows", "tt-windows", actions::ShowWindowOverview)
                                          : dimmed("windows", "Windows", "tt-windows", "The window overview (tick-tock-windows) is not running");
    windows.shortcut = "Meta+W"; // GUESS (see Apps)
    root.items.push_back(std::move(windows));

    // Context swaps the home pie for the context pie of what is under the
    // pointer (rule 1.5), which tick-tock-context-pies opens; dimmed in its
    // slot while it is not running.
    MenuItem context = env.contextPies ? leaf("context", "Context", "tt-context", actions::ShowContext)
                                       : dimmed("context", "Context", "tt-context", "The context pies (tick-tock-context-pies) are not running");
    context.shortcut = "Meta+C"; // GUESS (see Apps)
    root.items.push_back(std::move(context));

    // Table returns to the Table (rule 1.5). Until tick-tock-table exists, the
    // Table is Plasma's desktop: the host shows it (interpretation).
    MenuItem table = leaf("table", "Table", "tt-table", actions::ShowTable);
    table.shortcut = "Meta+T"; // artbook plate p. 58: the Table slice's quick-select is Meta+T
    root.items.push_back(std::move(table));

    root.items.push_back(powerSlice(env.power));
    root.items.push_back(settingsSlice(env));

    root.items.push_back(musicSlice(env));

    root.items.push_back(favoritesSlice(env));
    arrange(root.items, env);
    return menu;
}

const MenuItem *choosableLeaf(const Menu &menu, const std::vector<std::string> &path)
{
    std::size_t start = 0;
    if (!path.empty() && path.front() == menu.root.id) {
        bool slice = false; // a top-level slice with the root's id wins
        for (const MenuItem &c : menu.root.items) {
            slice = slice || c.id == path.front();
        }
        start = slice ? 0 : 1;
    }
    if (start >= path.size()) {
        return nullptr;
    }
    const MenuItem *item = &menu.root;
    for (std::size_t i = start; i < path.size(); ++i) {
        const MenuItem *next = nullptr;
        for (const MenuItem &c : item->items) {
            if (c.id == path[i]) {
                next = &c;
                break;
            }
        }
        if (!next || !next->enabled) {
            return nullptr;
        }
        item = next;
    }
    if (item->isSubmenu() || item->action.type.empty()) {
        return nullptr;
    }
    return item;
}

std::string inputSettingsModule(const std::string &input, const std::set<std::string> &installed)
{
    for (const auto &entry : InputSettingsModules) {
        if (input == entry[0] && installed.count(entry[1])) {
            return entry[1];
        }
    }
    for (const auto &entry : InputSettingsModules) {
        if (installed.count(entry[1])) {
            return entry[1];
        }
    }
    return {};
}

std::optional<pieengine::Anchor> fanToward(std::string_view side)
{
    // The first angle each fan covers, clockwise from 12 o'clock: a half
    // circle opening up covers left, up, right (270 to 450); a quarter fan
    // opening toward the top right covers up to right (0 to 90).
    struct Side {
        std::string_view name;
        pieengine::PieForm form;
        double spanStart;
    };
    static constexpr Side sides[] = {
        {"top", pieengine::PieForm::EdgeFan, 270},
        {"right", pieengine::PieForm::EdgeFan, 0},
        {"bottom", pieengine::PieForm::EdgeFan, 90},
        {"left", pieengine::PieForm::EdgeFan, 180},
        {"top-right", pieengine::PieForm::CornerFan, 0},
        {"bottom-right", pieengine::PieForm::CornerFan, 90},
        {"bottom-left", pieengine::PieForm::CornerFan, 180},
        {"top-left", pieengine::PieForm::CornerFan, 270},
    };
    for (const Side &s : sides) {
        if (s.name == side) {
            pieengine::Anchor anchor;
            anchor.form = s.form;
            anchor.spanStart = s.spanStart;
            anchor.hubless = true;
            return anchor;
        }
    }
    return std::nullopt;
}

} // namespace ticktock::homesearch
