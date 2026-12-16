// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "search.h"
#include "textfold.h"

#include <algorithm>
#include <cctype>
#include <utility>

using ticktock::pieengine::Menu;
using ticktock::pieengine::MenuItem;

namespace ticktock::homesearch
{

namespace
{
// Case-insensitive beyond ASCII: "é" finds "Écran" (HS-11).
std::string lower(const std::string &s)
{
    return foldCase(s);
}

bool startsWith(const std::string &s, const std::string &prefix)
{
    return s.compare(0, prefix.size(), prefix) == 0;
}

bool endsWith(const std::string &s, const std::string &suffix)
{
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

constexpr Source sourceOrder[] = {Source::Target, Source::OpenWith, Source::Windows, Source::Apps,  Source::Files,
                                  Source::Settings, Source::Shell, Source::Answers, Source::Other, Source::Web};
} // namespace

std::string sourceTitle(Source source)
{
    switch (source) {
    case Source::Target:
        return "Actions";
    case Source::OpenWith:
        return "Open with";
    case Source::Windows:
        return "Open windows";
    case Source::Apps:
        return "Applications";
    case Source::Files:
        return "Files";
    case Source::Settings:
        return "Settings";
    case Source::Shell:
        return "Home pie";
    case Source::Answers:
        return "Answers";
    case Source::Other:
        return "More";
    case Source::Web:
        return "Web";
    }
    return {};
}

Source sourceOfRunner(const std::string &runnerId, const std::string &category)
{
    // Runner ids as KRunner 6 reports them (tests/probe). Third-party D-Bus
    // runners fall to Other, before the web (interpretation).
    static const std::map<std::string, Source> byRunner = {
        {"windows", Source::Windows}, // KWin's D-Bus windows runner
        {"krunner_services", Source::Apps},
        {"krunner_appstream", Source::Apps}, // apps to install (Discover)
        {"baloosearch", Source::Files},
        {"locations", Source::Files},
        {"krunner_placesrunner", Source::Files},
        {"krunner_recentdocuments", Source::Files},
        {"krunner_systemsettings", Source::Settings},
        // "Global Shortcuts": an app's actions ("Open New Window - Konsole"),
        // run as the app would run them, so with the apps (LW-42).
        {"krunner_keys", Source::Apps},
        {"krunner_powerdevil", Source::Settings},
        // Lock, log out and the like: with the power settings, not under
        // "More" (LW-57).
        {"krunner_sessions", Source::Settings},
        {"org.kde.plasma.sessions", Source::Settings},
        {"calculator", Source::Answers},
        {"org.kde.qalculate", Source::Answers},
        {"unitconverter", Source::Answers},
        {"krunner_unitconverter", Source::Answers},
        {"org.kde.datetime", Source::Answers},
        {"krunner_webshortcuts", Source::Web},
        {"krunner_bookmarksrunner", Source::Web},
    };
    if (auto it = byRunner.find(runnerId); it != byRunner.end()) {
        // The services runner also returns System Settings pages.
        if (it->second == Source::Apps && category == "System Settings") {
            return Source::Settings;
        }
        return it->second;
    }
    return Source::Other;
}

std::string appIdFromMatchData(const std::string &data)
{
    static const std::string prefix = "applications:";
    if (!startsWith(data, prefix)) {
        return {};
    }
    std::string id = data.substr(prefix.size());
    if (endsWith(id, ".desktop")) {
        id.resize(id.size() - 8);
    }
    return id;
}

std::string windowIdFromMatchId(const std::string &matchId)
{
    const auto open = matchId.find('{');
    if (!startsWith(matchId, "windows_") || open == std::string::npos || !endsWith(matchId, "}")) {
        return {};
    }
    return matchId.substr(open);
}

std::size_t Arrangement::size() const
{
    std::size_t n = 0;
    for (const Group &g : groups) {
        n += g.results.size();
    }
    return n;
}

namespace
{
/// 0: the text starts with the query, 1: a word does, 2: anything else.
int matchTier(const std::string &text, const std::string &q)
{
    if (q.empty()) {
        return 0;
    }
    const std::string t = lower(text);
    if (startsWith(t, q)) {
        return 0;
    }
    const auto pos = t.find(q);
    for (auto at = pos; at != std::string::npos; at = t.find(q, at + 1)) {
        // A byte of a UTF-8 letter (0x80 and up) is part of a word too.
        if (at > 0 && static_cast<unsigned char>(t[at - 1]) < 0x80 && !std::isalnum(static_cast<unsigned char>(t[at - 1]))) {
            return 1;
        }
    }
    return 2;
}

/// A window is as good a match as its own app: it ranks above that app (rule 2.45).
int effectiveTier(const std::vector<Result> &ranked, const Result &r, const std::string &q)
{
    int tier = matchTier(r.text, q);
    if (r.source == Source::Windows && !r.appId.empty()) {
        for (const Result &o : ranked) {
            if (o.source == Source::Apps && o.appId == r.appId) {
                tier = std::min(tier, matchTier(o.text, q));
            }
        }
    }
    return tier;
}
} // namespace

Arrangement arrange(std::vector<Result> ranked, const std::string &query)
{
    // 1. An open window ranks just above the app that owns it (rule 2.45):
    // move each such window in front of its app, keeping the rest in order.
    for (std::size_t i = 0; i < ranked.size(); ++i) {
        if (ranked[i].source != Source::Windows || ranked[i].appId.empty()) {
            continue;
        }
        for (std::size_t j = 0; j < i; ++j) {
            if (ranked[j].source == Source::Apps && ranked[j].appId == ranked[i].appId) {
                Result window = std::move(ranked[i]);
                ranked.erase(ranked.begin() + std::ptrdiff_t(i));
                ranked.insert(ranked.begin() + std::ptrdiff_t(j), std::move(window));
                break;
            }
        }
    }

    // 2. The best match.
    auto firstEnabled = [&](auto pred) -> std::optional<std::size_t> {
        for (std::size_t i = 0; i < ranked.size(); ++i) {
            if (ranked[i].enabled && pred(ranked[i])) {
                return i;
            }
        }
        return std::nullopt;
    };
    std::optional<std::size_t> best = firstEnabled([](const Result &r) {
        return r.source == Source::Target;
    });
    if (!best) {
        best = firstEnabled([](const Result &r) {
            return r.source == Source::OpenWith;
        });
    }
    if (!best) {
        best = firstEnabled([](const Result &r) {
            return r.source == Source::Answers;
        });
    }
    if (!best) {
        // The web comes last (rule 2.45), so it is the best match only when
        // nothing else answered.
        const std::string q = lower(query);
        if (!q.empty()) {
            // An app whose name starts with the query leads the prefix matches.
            best = firstEnabled([&](const Result &r) {
                return (r.source == Source::Apps || r.source == Source::Windows) && effectiveTier(ranked, r, q) == 0;
            });
        }
        for (int tier = 0; tier <= 2 && !best; ++tier) {
            best = firstEnabled([&](const Result &r) {
                return r.source != Source::Web && effectiveTier(ranked, r, q) == tier;
            });
        }
    }
    if (!best) {
        best = firstEnabled([](const Result &) {
            return true;
        });
    }

    // 3. Groups: the best match's first, then the rest in Source order.
    Arrangement out;
    std::vector<Source> order;
    if (best) {
        order.push_back(ranked[*best].source);
    }
    for (Source s : sourceOrder) {
        if (!best || s != ranked[*best].source) {
            order.push_back(s);
        }
    }
    for (Source s : order) {
        Group g;
        g.source = s;
        g.title = sourceTitle(s);
        if (best && s == ranked[*best].source) {
            g.results.push_back(ranked[*best]);
        }
        for (std::size_t i = 0; i < ranked.size(); ++i) {
            if (ranked[i].source == s && (!best || i != *best)) {
                g.results.push_back(ranked[i]);
            }
        }
        if (!g.results.empty()) {
            out.groups.push_back(std::move(g));
        }
    }
    return out;
}

std::vector<Result> searchMenu(const Menu &menu, const std::string &query, Source source, const std::vector<std::string> &skipTypes)
{
    const std::string q = lower(query);
    if (q.empty()) {
        return {};
    }
    struct Found {
        int score; // twice 0: label starts with the query, 1: a word does, 2: contains it; plus 1 for a ring
        std::size_t order;
        Result result;
    };
    std::vector<Found> found;
    std::vector<std::string> path;
    std::vector<std::string> labels;
    // The icons of the rings on the way down: a slice that ships none (an
    // app's own action, Qt's "Copy Link Location") shows its ring's (LW-64).
    std::vector<std::string> icons;

    // A submenu with something to choose in it (the shell's own pies only:
    // choosing it opens the pie there, LW-57).
    // A control that opens in the pie's place, such as Music: chosen in the
    // same way. (A flip or a pull is worked on the pie itself.)
    const auto opensThere = [](const MenuItem &item) {
        using pieengine::ControlType;
        return item.isControl() && item.control.type != ControlType::Flip && item.control.type != ControlType::Pull
            && item.control.type != ControlType::Unknown;
    };
    auto choosable = [&](auto &&self, const MenuItem &item) -> bool {
        return std::any_of(item.items.begin(), item.items.end(), [&](const MenuItem &c) {
            return c.enabled && (c.isSubmenu() ? self(self, c) : !c.action.type.empty());
        });
    };
    auto visit = [&](auto &&self, const MenuItem &item) -> void {
        for (const MenuItem &child : item.items) {
            path.push_back(child.id);
            const bool submenu = child.isSubmenu();
            if (submenu) {
                labels.push_back(child.label);
                icons.push_back(child.icon.empty() && !icons.empty() ? icons.back() : child.icon);
                self(self, child);
                icons.pop_back();
                labels.pop_back();
            }
            if ((submenu && source == Source::Shell && child.enabled && choosable(choosable, child))
                || (!submenu && source == Source::Shell && child.enabled && opensThere(child))
                || (!submenu && child.enabled && !child.action.type.empty()
                    && std::find(skipTypes.begin(), skipTypes.end(), child.action.type) == skipTypes.end())) {
                const std::string label = lower(child.label);
                int score = -1;
                if (startsWith(label, q)) {
                    score = 0;
                } else if (label.find(" " + q) != std::string::npos) {
                    score = 1;
                } else if (label.find(q) != std::string::npos) {
                    score = 2;
                }
                if (score >= 0) {
                    Result r;
                    r.source = source;
                    r.text = child.label;
                    // Where the slice lives, e.g. "Power actions" (interpretation).
                    for (const std::string &l : labels) {
                        r.subtext += (r.subtext.empty() ? "" : " · ") + l;
                    }
                    if (r.subtext.empty()) {
                        r.subtext = child.description;
                    }
                    r.icon = !child.icon.empty() || icons.empty() ? child.icon : icons.back();
                    r.shortcut = child.shortcut;
                    r.path = path;
                    for (const std::string &part : path) {
                        r.id += (r.id.empty() ? "" : "/") + part;
                    }
                    r.actionType = child.action.type;
                    r.actionArgs = child.action.args;
                    // A slice before a ring with the same match.
                    found.push_back({2 * score + (submenu ? 1 : 0), found.size(), std::move(r)});
                }
            }
            path.pop_back();
        }
    };
    visit(visit, menu.root);

    std::stable_sort(found.begin(), found.end(), [](const Found &a, const Found &b) {
        return a.score < b.score;
    });
    std::vector<Result> out;
    for (std::size_t i = 0; i < found.size(); ++i) {
        found[i].result.sourceRow = int(i);
        out.push_back(std::move(found[i].result));
    }
    return out;
}

// ---- SearchSession -------------------------------------------------------------

void SearchSession::start(const std::string &firstText, const std::string &target)
{
    reset();
    m_active = true;
    m_query = firstText;
    m_target = target;
}

void SearchSession::reset()
{
    *this = SearchSession();
}

const Result *SearchSession::selected() const
{
    if (m_group < m_arrangement.groups.size() && m_row < m_arrangement.groups[m_group].results.size()) {
        return &m_arrangement.groups[m_group].results[m_row];
    }
    return nullptr;
}

void SearchSession::selectBest()
{
    m_group = 0;
    m_row = 0;
    m_moved = false;
    m_actionsShown = false;
    m_action = 0;
}

namespace
{
bool sameResult(const Result &a, const Result &b)
{
    if (!a.id.empty() || !b.id.empty()) {
        return a.source == b.source && a.id == b.id;
    }
    return a.source == b.source && a.text == b.text && a.subtext == b.subtext;
}
} // namespace

int SearchSession::selectedIndex() const
{
    if (!selected()) {
        return -1;
    }
    std::size_t n = 0;
    for (std::size_t g = 0; g < m_group; ++g) {
        n += m_arrangement.groups[g].results.size();
    }
    return int(n + m_row);
}

void SearchSession::setArrangement(Arrangement arrangement)
{
    // The selected result, and which of the results equal to it it is (the
    // second of three windows titled alike stays the second).
    std::optional<Result> keep;
    std::size_t occurrence = 0;
    if (m_moved && selected()) {
        keep = *selected();
        const std::size_t at = std::size_t(selectedIndex());
        std::size_t i = 0;
        for (const Group &group : m_arrangement.groups) {
            for (const Result &r : group.results) {
                if (i++ < at && sameResult(r, *keep)) {
                    ++occurrence;
                }
            }
        }
    }
    m_arrangement = std::move(arrangement);
    if (keep) {
        std::size_t seen = 0;
        std::optional<std::pair<std::size_t, std::size_t>> found;
        for (std::size_t g = 0; g < m_arrangement.groups.size() && !(found && seen > occurrence); ++g) {
            const auto &rs = m_arrangement.groups[g].results;
            for (std::size_t r = 0; r < rs.size(); ++r) {
                if (sameResult(rs[r], *keep)) {
                    found = {g, r}; // the last one there is, if fewer are left
                    if (seen++ == occurrence) {
                        break;
                    }
                }
            }
        }
        if (found) {
            m_group = found->first;
            m_row = found->second;
            const auto &now = m_arrangement.groups[m_group].results[m_row];
            if (m_actionsShown && m_action >= int(now.actions.size())) {
                m_actionsShown = false;
                m_action = 0;
            }
            return;
        }
    }
    selectBest();
}

Outcome SearchSession::runSelected()
{
    const Result *r = selected();
    if (!r || !r->enabled) {
        return {};
    }
    Outcome o;
    o.result = *r;
    if (r->source == Source::Answers && !m_actionsShown) {
        o.kind = Outcome::CopyAnswer;
        return o;
    }
    o.kind = Outcome::Run;
    o.action = m_actionsShown ? m_action : -1;
    return o;
}

Outcome SearchSession::activate(std::size_t group, std::size_t row)
{
    if (group >= m_arrangement.groups.size() || row >= m_arrangement.groups[group].results.size()) {
        return {};
    }
    m_group = group;
    m_row = row;
    m_moved = true;
    m_actionsShown = false;
    m_action = 0;
    return runSelected();
}

Outcome SearchSession::activateAction(int action)
{
    const Result *r = selected();
    if (!m_actionsShown || !r || action < 0 || action >= int(r->actions.size())) {
        return {};
    }
    m_action = action;
    return runSelected();
}

Outcome SearchSession::key(const Key &key)
{
    if (!m_active) {
        return {};
    }
    // Any key but Ctrl+A itself ends a select-all; typing and Backspace use it first.
    const bool allSelected = m_allSelected && !m_query.empty();
    m_allSelected = false;
    switch (key.kind) {
    case Key::Text:
        if (key.text.empty()) {
            m_allSelected = allSelected;
            return {};
        }
        m_query = allSelected ? key.text : m_query + key.text;
        selectBest();
        return {Outcome::QueryChanged, std::nullopt, -1};

    case Key::SelectAll:
        if (m_query.empty()) {
            return {};
        }
        m_allSelected = true;
        return {Outcome::Moved, std::nullopt, -1};

    case Key::DeleteWord: {
        // The last word and the spaces after it; an empty field stays
        // (only Backspace brings back the pie).
        if (allSelected) {
            m_query.clear();
            selectBest();
            return {Outcome::QueryChanged, std::nullopt, -1};
        }
        if (m_query.empty()) {
            return {};
        }
        std::size_t n = m_query.size();
        while (n > 0 && m_query[n - 1] == ' ') {
            --n;
        }
        while (n > 0 && m_query[n - 1] != ' ') {
            --n;
        }
        m_query.resize(n);
        selectBest();
        return {Outcome::QueryChanged, std::nullopt, -1};
    }

    case Key::Backspace:
        if (allSelected) {
            m_query.clear();
            selectBest();
            return {Outcome::QueryChanged, std::nullopt, -1};
        }
        if (!m_query.empty()) {
            // Remove the last UTF-8 character.
            std::size_t n = m_query.size() - 1;
            while (n > 0 && (static_cast<unsigned char>(m_query[n]) & 0xC0) == 0x80) {
                --n;
            }
            m_query.resize(n);
            selectBest();
            return {Outcome::QueryChanged, std::nullopt, -1};
        }
        if (hasChip()) {
            // Backspace past the first letter removes the chip; the search
            // then covers the whole system (rule 2.48).
            m_target.clear();
            selectBest();
            return {Outcome::QueryChanged, std::nullopt, -1};
        }
        // Backspace on an empty field brings back the pie (rule 2.49).
        m_active = false;
        return {Outcome::RestorePie, std::nullopt, -1};

    case Key::Escape:
        m_active = false;
        return {Outcome::RestorePie, std::nullopt, -1};

    case Key::Enter:
        return runSelected();

    case Key::Up:
    case Key::Down: {
        // One row at a time, across groups (rule 2.46); no wrapping.
        if (!selected()) {
            return {};
        }
        std::size_t g = m_group;
        std::size_t r = m_row;
        if (key.kind == Key::Down) {
            if (r + 1 < m_arrangement.groups[g].results.size()) {
                ++r;
            } else if (g + 1 < m_arrangement.groups.size()) {
                ++g;
                r = 0;
            } else {
                return {};
            }
        } else {
            if (r > 0) {
                --r;
            } else if (g > 0) {
                --g;
                r = m_arrangement.groups[g].results.size() - 1;
            } else {
                return {};
            }
        }
        m_group = g;
        m_row = r;
        m_moved = true;
        m_actionsShown = false;
        m_action = 0;
        return {Outcome::Moved, std::nullopt, -1};
    }

    case Key::Tab:
    case Key::BackTab: {
        // Tab jumps to the next group (rule 2.46), wrapping round;
        // Shift+Tab to the previous one (interpretation).
        const std::size_t n = m_arrangement.groups.size();
        if (n < 2) {
            return {};
        }
        m_group = key.kind == Key::Tab ? (m_group + 1) % n : (m_group + n - 1) % n;
        m_row = 0;
        m_moved = true;
        m_actionsShown = false;
        m_action = 0;
        return {Outcome::Moved, std::nullopt, -1};
    }

    case Key::Right: {
        // Right shows the result's actions as a row of buttons (rule 2.46);
        // again, it steps along them (interpretation).
        const Result *r = selected();
        if (!r || r->actions.empty()) {
            return {};
        }
        if (!m_actionsShown) {
            m_actionsShown = true;
            m_action = 0;
        } else if (m_action + 1 < int(r->actions.size())) {
            ++m_action;
        } else {
            return {};
        }
        m_moved = true;
        return {Outcome::Moved, std::nullopt, -1};
    }

    case Key::Left:
        // Left steps back along the actions and hides them from the first.
        if (!m_actionsShown) {
            return {};
        }
        if (m_action > 0) {
            --m_action;
        } else {
            m_actionsShown = false;
        }
        return {Outcome::Moved, std::nullopt, -1};
    }
    return {};
}

std::vector<Result> searchOpenWith(const std::vector<OpenWithApp> &apps, const std::string &query)
{
    const std::string q = lower(query);
    if (q.empty()) {
        return {};
    }
    auto score = [&q](const std::string &text) {
        const std::string t = lower(text);
        if (startsWith(t, q)) {
            return 0;
        }
        if (t.find(" " + q) != std::string::npos) {
            return 1;
        }
        if (t.find(q) != std::string::npos) {
            return 2;
        }
        return -1;
    };
    struct Found {
        int score;
        Result result;
    };
    std::vector<Found> found;
    for (const OpenWithApp &app : apps) {
        int sc = score(app.name);
        if (sc < 0) {
            sc = score(app.genericName);
            if (sc >= 0) {
                sc += 3; // the generic name after every name
            }
        }
        if (sc < 0) {
            continue;
        }
        Result r;
        r.source = Source::OpenWith;
        r.text = app.name;
        r.subtext = app.genericName;
        r.icon = app.icon;
        r.appId = app.id;
        r.id = app.id;
        found.push_back({sc, std::move(r)});
    }
    std::stable_sort(found.begin(), found.end(), [](const Found &a, const Found &b) {
        return a.score < b.score;
    });
    std::vector<Result> out;
    for (std::size_t i = 0; i < found.size(); ++i) {
        found[i].result.sourceRow = int(i);
        out.push_back(std::move(found[i].result));
    }
    return out;
}

} // namespace ticktock::homesearch
