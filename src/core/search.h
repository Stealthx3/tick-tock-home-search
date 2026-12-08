// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The search overlay's model, independent of KRunner and of drawing (artbook
// rules 2.44 to 2.49, plates pp. 58 to 62):
//
// - arrange(): results grouped by source, an open window above the app that
//   owns it, the best match first (rules 2.45 to 2.48). KRunner's own order
//   is the ranking; the check-first notes in docs/status.md say what KRunner
//   already does and what this adds.
// - searchMenu(): slices of the shell's own pies as results (rule 2.45), and a
//   context pie's own actions (rule 2.48).
// - SearchSession: the field and the keys: typing, Backspace, Esc, Enter, Up,
//   Down, Tab, Right and Left (rules 2.46 to 2.49).

#pragma once

#include <menu.h>

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace ticktock::homesearch
{

/// Where a result comes from. The order is the listing order of rule 2.45:
/// the target's own actions first (rule 2.48), then open windows, apps,
/// files, settings, slices of the shell's pies, calculator and units, and the
/// web last. Other runners' results sit just before the web (interpretation).
enum class Source { Target, OpenWith, Windows, Apps, Files, Settings, Shell, Answers, Other, Web };

/// The group's heading. The plates name the groups but draw no headings'
/// text; this wording is kept by the maintainer's decision of 2026-12-01.
std::string sourceTitle(Source source);

/// Which source a KRunner result belongs to, from its runner's id and its
/// category (table measured with tests/probe, docs/status.md).
Source sourceOfRunner(const std::string &runnerId, const std::string &category);

/// The desktop file id an app result names ("applications:org.kde.konsole.desktop"
/// gives "org.kde.konsole"), or empty.
std::string appIdFromMatchData(const std::string &data);

/// KWin's window id inside a window result's id ("windows_0_{uuid}" gives
/// "{uuid}"), or empty.
std::string windowIdFromMatchId(const std::string &matchId);

struct Result {
    Source source = Source::Other;
    std::string text;
    std::string subtext;
    std::string icon;
    std::string category; ///< KRunner's category name.
    double categoryRelevance = 0;
    double relevance = 0;
    int sourceRow = -1; ///< Row in KRunner's model when it was read (it can move since: run by `id`), or index into the menu results.
    /// What names this result across arrangements: KRunner's match id, a
    /// slice's id path, an app's desktop id; empty for the web row.
    std::string id;
    std::string appId; ///< Apps: their own desktop id. Windows: the owning app's.
    std::vector<std::string> actions; ///< Labels of the result's own actions (rule 2.46).
    std::vector<std::string> actionIcons; ///< Their icon names, in the same order.
    bool enabled = true;
    // Slices (Shell and Target results):
    std::string shortcut; ///< The slice's quick-select, shown with it (plate p. 58).
    std::vector<std::string> path; ///< Id path in its menu.
    std::string actionType;
    std::map<std::string, std::string> actionArgs;
};

struct Group {
    Source source = Source::Other;
    std::string title;
    std::vector<Result> results;
};

/// Grouped results. When `groups` is not empty, the best match is
/// groups[0].results[0] (rule 2.46: on top, in the accent color).
struct Arrangement {
    std::vector<Group> groups;
    bool hasBest() const
    {
        return !groups.empty() && !groups.front().results.empty() && groups.front().results.front().enabled;
    }
    const Result *best() const
    {
        return hasBest() ? &groups.front().results.front() : nullptr;
    }
    std::size_t size() const;
};

/// Arranges results given in ranking order (KRunner's order, then the
/// shell's own slices):
/// 1. A window ranks just above the app that owns it (rule 2.45).
/// 2. The best match is the first enabled result in that ranking, except that
///    a calculator or unit answer is the best match whenever there is one
///    (rule 2.47), the target's own actions come before everything (rule
///    2.48), then its Open with apps (interpretation: they are the target's
///    actions too, the context pie's Open slice), and the web is the best match only when nothing else answered
///    (rule 2.45: the web last). With a `query`, the generic best match is the
///    first result in the best match tier: a name that starts with the query,
///    then one with a word that does, then the rest (a name that only
///    contains the query mid-word never beats a prefix match).
/// 3. The best match's group comes first, then the others in Source order
///    (interpretation: the plates show the best match on top and the groups
///    in rule 2.45's order).
Arrangement arrange(std::vector<Result> ranked, const std::string &query = {});

/// The leaves of `menu` (every level) whose label matches `query`, as results
/// (for Source::Shell also the submenus with something to choose in them,
/// with an empty actionType: choosing one opens the pie there)
/// of `source`, best first: a label that starts with the query, then one with
/// a word that does, then one that contains it; case-insensitive (ASCII).
/// Leaves whose action type is in `skipTypes` are left out (the home pie's
/// apps, which KRunner already finds). Dimmed leaves are left out.
std::vector<Result> searchMenu(const pieengine::Menu &menu, const std::string &query, Source source, const std::vector<std::string> &skipTypes = {});

/// An app that opens a context pie's target files, for the overlay's "Open
/// with" group (rule 2.48; the integration session's call of 2026-12-01).
struct OpenWithApp {
    std::string id; ///< Desktop file id, without ".desktop".
    std::string name;
    std::string genericName;
    std::string icon;
};

/// The apps in `apps` (in the system's preference order, the preferred one
/// first) whose name or generic name matches `query`, as OpenWith results,
/// best first: a name that starts with the query, then one with a word that
/// does, then one that contains it, then a generic name that does any of
/// these; case-insensitive (ASCII). Each result's `appId` is the app's id.
std::vector<Result> searchOpenWith(const std::vector<OpenWithApp> &apps, const std::string &query);

/// A key the overlay handles.
struct Key {
    /// DeleteWord (Ctrl+Backspace) and SelectAll (Ctrl+A) edit the field
    /// (HS-17, the maintainer's decision); a paste (Ctrl+V) is Text.
    enum Kind { Text, Backspace, Escape, Enter, Up, Down, Tab, BackTab, Left, Right, DeleteWord, SelectAll };
    Kind kind = Text;
    std::string text; ///< For Text: what was typed (UTF-8).
};

/// What the host must do after a key.
struct Outcome {
    enum Kind {
        None, ///< Nothing changed.
        Moved, ///< The selection or the actions row changed.
        QueryChanged, ///< Run the new query (the chip may have gone: hasChip()).
        RestorePie, ///< Bring back the replaced pie in its place, with the same aim (rule 2.49).
        Run, ///< Run `result` (its action `action`, or the result itself when -1).
        CopyAnswer, ///< Copy `result->text` and close (rule 2.47).
    };
    Kind kind = None;
    std::optional<Result> result;
    int action = -1;
};

class SearchSession
{
public:
    /// Typing a letter or number in a pie (rule 2.44): the field opens with
    /// it. `target` is the context pie's target name for the chip, or empty
    /// in the home pie (rule 2.48).
    void start(const std::string &firstText, const std::string &target = {});
    void reset();

    bool active() const
    {
        return m_active;
    }
    const std::string &query() const
    {
        return m_query;
    }
    bool hasChip() const
    {
        return !m_target.empty();
    }
    const std::string &target() const
    {
        return m_target;
    }

    /// New results for the current query. The selection stays on the best
    /// match until the person moves it; after that it follows the same result
    /// if it is still there: the same `id` (or, without one, the same source,
    /// text and subtext), and among equal results the same occurrence, so
    /// several windows with one title each stay reachable.
    void setArrangement(Arrangement arrangement);
    const Arrangement &arrangement() const
    {
        return m_arrangement;
    }

    Outcome key(const Key &key);
    /// A click on a row (pointer input): select it and run it.
    Outcome activate(std::size_t group, std::size_t row);
    /// A click on one of the selected row's action buttons, or its press
    /// action for a screen reader: run that action.
    Outcome activateAction(int action);

    std::size_t selectedGroup() const
    {
        return m_group;
    }
    std::size_t selectedRow() const
    {
        return m_row;
    }
    bool actionsShown() const
    {
        return m_actionsShown;
    }
    /// The whole query is selected (Ctrl+A): what is typed next replaces it,
    /// and Backspace empties the field.
    bool allSelected() const
    {
        return m_allSelected;
    }
    int actionIndex() const
    {
        return m_action;
    }
    const Result *selected() const;
    /// The selected row counted through every group, best first (-1: none).
    int selectedIndex() const;

private:
    Outcome runSelected();
    void selectBest();

    bool m_active = false;
    std::string m_query;
    std::string m_target;
    Arrangement m_arrangement;
    std::size_t m_group = 0;
    std::size_t m_row = 0;
    bool m_moved = false;
    bool m_actionsShown = false;
    bool m_allSelected = false;
    int m_action = 0;
};

} // namespace ticktock::homesearch
