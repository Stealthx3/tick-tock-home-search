// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The search overlay's controller: a front end on the KRunner framework
// (artbook rule 2.45; case study pp. 37 and 38). It runs the query through
// KRunner's own ResultsModel, so every KRunner runner answers exactly as in
// KRunner, adds the shell's own slices and a context pie's target (rules 2.45
// and 2.48), arranges them with the core's rules (src/core/search.h) and
// handles the field's keys. SearchOverlay.qml draws it.
//
// It never talks to Plasma: what KWin knows about a window (which app owns
// it) comes through `windowInfo`, an object the host provides.

#pragma once

#include <QModelIndex>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QVariantList>
#include <qqmlregistration.h>

#include <search.h>

#include <memory>
#include <optional>

namespace KRunner
{
class ResultsModel;
class RunnerManager;
}

class SearchController : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool active READ active NOTIFY changed)
    Q_PROPERTY(QString query READ query NOTIFY changed)
    /// The context pie's target, shown as a chip after the query (rule 2.48).
    Q_PROPERTY(QString chip READ chip NOTIFY changed)
    /// What the target is called in a slice's line ("file" gives "Slice of this file's pie", p. 62); empty reads "Slice of this pie".
    Q_PROPERTY(QString targetNoun MEMBER m_targetNoun NOTIFY changed)
    /// One map per group: title, source, and rows (text, subtext, icon,
    /// shortcut, heading, best, answer, enabled, actions, actionIcons). The
    /// selection is apart from it (below), so moving it builds no new rows.
    Q_PROPERTY(QVariantList groups READ groups NOTIFY groupsChanged)
    /// The selected row: its group and its row in `groups` (-1: none), and
    /// counted through every group, best first (as describe() lists them).
    Q_PROPERTY(int selectedGroup READ selectedGroup NOTIFY selectionChanged)
    Q_PROPERTY(int selectedRow READ selectedRow NOTIFY selectionChanged)
    Q_PROPERTY(int selectedIndex READ selectedIndex NOTIFY selectionChanged)
    /// The selected row's actions shown as buttons (rule 2.46), and which one is aimed (-1: none).
    Q_PROPERTY(bool actionsShown READ actionsShown NOTIFY selectionChanged)
    Q_PROPERTY(int actionIndex READ actionIndex NOTIFY selectionChanged)
    /// The whole query is selected (Ctrl+A, HS-17): the next key replaces it.
    Q_PROPERTY(bool allSelected READ allSelected NOTIFY selectionChanged)
    Q_PROPERTY(QString bestText READ bestText NOTIFY changed)
    Q_PROPERTY(int resultCount READ resultCount NOTIFY changed)
    Q_PROPERTY(bool querying READ querying NOTIFY queryingChanged)
    /// The home pie's menu document (docs/menu-model.md of tick-tock-pie-engine):
    /// its slices are found as the shell's own results (rule 2.45).
    Q_PROPERTY(QString shellMenu READ shellMenu WRITE setShellMenu NOTIFY shellMenuChanged)
    /// Optional, from the host: an object with an invokable
    /// `void lookUpWindow(QString windowId)` (KWin's window id) that answers
    /// with a signal `desktopFileFound(QString windowId, QString desktopFile)`
    /// (asynchronous, HS-14).
    Q_PROPERTY(QObject *windowInfo READ windowInfo WRITE setWindowInfo NOTIFY windowInfoChanged)

public:
    explicit SearchController(QObject *parent = nullptr);
    ~SearchController() override;

    /// Whether a key typed into an open pie starts the search: a letter, a
    /// number, or a path's "/" or "~" (LW-79), with no Ctrl, Alt or Meta
    /// (rules 2.35 and 2.44).
    Q_INVOKABLE bool isSearchKey(const QString &text, int modifiers) const;
    /// A key combination as Qt writes it ("Meta+T"), for quick-selects.
    Q_INVOKABLE QString combination(int key, int modifiers) const;

    /// Opens the field with the typed character. A context pie passes its
    /// target's name and its own menu document (rule 2.48), and for files
    /// their URLs: the apps that open them make the "Open with" group (with
    /// KService in the build; openWithRequested runs one).
    Q_INVOKABLE void start(const QString &text, const QString &targetLabel = QString(), const QString &targetMenu = QString(),
                           const QStringList &targetUrls = QStringList());
    /// The overlay's keys. Returns false for combinations with Ctrl, Alt or
    /// Meta, which still select the pie's slices (rule 2.44): the caller
    /// offers them to the pie.
    Q_INVOKABLE bool keyPressed(int key, const QString &text, int modifiers);
    /// A click on a row.
    Q_INVOKABLE void activate(int group, int row);
    /// A click on the selected row's action button `action` (rule 2.46).
    Q_INVOKABLE void runAction(int action);
    /// The context trigger on a row (a right-click, a press and hold; rule
    /// 2.17): an app's row (Apps, Open with) asks for its app-icon pie at
    /// (x, y), the overlay's coordinates, through appContextRequested.
    /// Returns whether the row is an app's.
    Q_INVOKABLE bool requestAppContext(int group, int row, qreal x, qreal y);
    /// The Menu key or Shift+F10 (rule 2.18): as requestAppContext, for the
    /// selected row.
    Q_INVOKABLE bool requestSelectedAppContext(qreal x, qreal y);
    /// The small hub button at the end of the field (rule 2.49).
    Q_INVOKABLE void restore();
    Q_INVOKABLE void reset();
    /// Loads KRunner's plugins now, so the first search of a login does not
    /// wait for them (115 ms on the Dell, 6 ms after this). For the host, at
    /// a moment when nobody waits. All but the unit converter: it asks the
    /// internet for currency rates when it loads, so it comes with the first
    /// search that has a number and a unit's first letter, without which there
    /// is nothing to convert. Does nothing the second time.
    Q_INVOKABLE void prepare();
    /// For tests: one line per result, "<group>\t<text>\t<subtext>\t<KRunner's
    /// category>", best first (the category is empty for rows not from KRunner).
    Q_INVOKABLE QString describe() const;
    /// For tests: KRunner's model behind the results (a KRunner::ResultsModel),
    /// so a test can give it a RunnerManager of its own.
    Q_INVOKABLE QObject *resultsModel();

    bool active() const;
    QString query() const;
    QString chip() const;
    QVariantList groups() const;
    int selectedGroup() const;
    int selectedRow() const;
    int selectedIndex() const;
    bool actionsShown() const;
    int actionIndex() const;
    bool allSelected() const;
    QString bestText() const;
    int resultCount() const;
    bool querying() const;
    QString shellMenu() const;
    void setShellMenu(const QString &json);
    QObject *windowInfo() const;
    void setWindowInfo(QObject *info);

Q_SIGNALS:
    void changed();
    /// Only when the rows differ: KRunner answers often, and a new list rebuilds every delegate.
    void groupsChanged();
    void selectionChanged();
    void queryingChanged();
    void shellMenuChanged();
    void windowInfoChanged();
    /// Bring back the replaced pie in its place, with the same aim (rule 2.49).
    void restoreRequested();
    /// Something ran: close the pie.
    void closeRequested();
    /// A slice of the shell's pies or of the target was chosen: the host runs
    /// its action as if the slice had been chosen in the pie.
    void sliceRequested(const QStringList &path, const QString &actionType, const QVariantMap &actionArgs);
    /// A ring of the shell's pie was chosen (its ids from the root): the
    /// host brings the pie back open at that ring.
    void submenuRequested(const QStringList &path);
    /// An "Open with" result was chosen: the host opens `urls` with the app
    /// `app` (a desktop file id, without ".desktop").
    void openWithRequested(const QString &app, const QStringList &urls);
    /// The app-icon pie for `app` (a desktop file id) at (x, y), the
    /// overlay's coordinates (tick-tock-context-pies' ShowAppActions).
    void appContextRequested(const QString &app, qreal x, qreal y);
    /// A result was chosen and runs, or an answer was copied: the host plays
    /// the select chime, as for a slice (maintainer, 2026-12-17). Not for a
    /// ring of the home pie, nor when nothing runs.
    void chosen();
    /// A KRunner result ran (for logs and tests).
    void ran(const QString &group, const QString &text);
    /// An answer was copied (rule 2.47).
    void answerCopied(const QString &text);

private Q_SLOTS:
    void onDesktopFileFound(const QString &windowId, const QString &desktopFile);

private:
    void ensureModel();
    /// Every plugin from now on, the unit converter too.
    void allowConverter();
    /// With no rates saved, or old ones, the converter knows "usd" only once
    /// the new ones are there, a moment after the search that loaded it, and
    /// KRunner does not ask it again by itself.
    void askAgain();
    void runQuery();
    void scheduleRebuild();
    void rebuild();
    void apply(const ticktock::homesearch::Outcome &outcome);
    void applyKey(const ticktock::homesearch::Key &key);
    /// The row of KRunner's model that holds `result` now, by its match id.
    QModelIndex modelIndexOf(const ticktock::homesearch::Result &result) const;
    QString appForWindow(const QString &windowId);

    std::unique_ptr<KRunner::ResultsModel> m_model;
    /// The model's own manager while the unit converter is kept out of it.
    QPointer<KRunner::RunnerManager> m_withoutConverter;
    QTimer m_askAgain;
    int m_asksLeft = 0; ///< askAgain(), after the converter was loaded.
    ticktock::homesearch::SearchSession m_session;
    QString m_shellJson;
    std::optional<ticktock::pieengine::Menu> m_shell;
    std::optional<ticktock::pieengine::Menu> m_target;
    QStringList m_targetUrls;
    QString m_targetNoun;
    std::vector<ticktock::homesearch::OpenWithApp> m_openWith;
    QPointer<QObject> m_windowInfo;
    QHash<QString, QString> m_windowApps;
    QTimer m_rebuild;
    QVariantList m_groups;
};
