// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "searchcontroller.h"

#ifdef TICKTOCK_HOMESEARCH_HAS_KIO
#include <KUriFilter>
#endif
#include <QHash>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QIcon>
#include <QRegularExpression>
#include <QUrl>
#include <homemenu.h>
#include <menuformat.h>

#include <KPluginMetaData>
#include <KRunner/AbstractRunner>
#include <KRunner/Action>
#include <KRunner/QueryMatch>
#include <KRunner/ResultsModel>
#include <KRunner/RunnerManager>

#ifdef TICKTOCK_HOMESEARCH_HAS_KSERVICE
#include <KApplicationTrader>
#include <QMimeDatabase>
#include <QSet>
#include <QUrl>
#endif

#include <QClipboard>

#include <algorithm>
#include <QGuiApplication>
#include <QKeySequence>
#include <QLoggingCategory>

using namespace ticktock::homesearch;
using namespace Qt::StringLiterals;

// QT_LOGGING_RULES="org.ticktock.homesearch.debug=true" logs every arrangement.
Q_LOGGING_CATEGORY(lcSearch, "org.ticktock.homesearch", QtWarningMsg)

namespace
{
QString q(const std::string &s)
{
    return QString::fromStdString(s);
}
std::string s(const QString &q)
{
    return q.toStdString();
}
/// Whether there could be something to convert: a number, and more than a
/// sum, "5 k" but not "5" or "5+6". Wide on purpose: what it lets through
/// only loads the converter, which then decides.
bool couldConvert(const QString &query)
{
    static const QString ofSums = u" .,+-*/()=^%"_s;
    bool number = false, more = false;
    for (const QChar c : query) {
        number = number || c.isNumber();
        more = more || !(c.isNumber() || ofSums.contains(c));
    }
    return number && more;
}
constexpr Qt::KeyboardModifiers quickSelectModifiers = Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier;

/// The apps that open every one of `urls`, in the system's preference order
/// for the first one's type (the preferred app first). Empty without KService.
std::vector<OpenWithApp> appsForUrls(const QStringList &urls)
{
    std::vector<OpenWithApp> out;
#ifdef TICKTOCK_HOMESEARCH_HAS_KSERVICE
    QMimeDatabase db;
    QStringList types;
    for (const QString &text : urls) {
        const QUrl url = QUrl::fromUserInput(text);
        const QMimeType type = url.isLocalFile() ? db.mimeTypeForFile(url.toLocalFile()) : db.mimeTypeForUrl(url);
        if (type.isValid() && !types.contains(type.name())) {
            types << type.name();
        }
    }
    if (types.isEmpty()) {
        return out;
    }
    const KService::List first = KApplicationTrader::queryByMimeType(types.first());
    QList<QSet<QString>> others;
    for (qsizetype i = 1; i < types.size(); ++i) {
        QSet<QString> ids;
        for (const KService::Ptr &service : KApplicationTrader::queryByMimeType(types.at(i))) {
            ids.insert(service->storageId());
        }
        others << ids;
    }
    for (const KService::Ptr &service : first) {
        const QString storageId = service->storageId();
        if (std::any_of(others.cbegin(), others.cend(), [&](const QSet<QString> &ids) {
                return !ids.contains(storageId);
            })) {
            continue;
        }
        QString id = storageId;
        if (id.endsWith(u".desktop"_s)) {
            id.chop(8);
        }
        out.push_back({s(id), s(service->name()), s(service->genericName()), s(service->icon())});
    }
#else
    Q_UNUSED(urls)
#endif
    return out;
}
constexpr const char *webSearchType = "web.search";

/// The default search engine's address for `query`, or empty where none is
/// set up or the build has no KIO.
QUrl webSearchUrl(const QString &query)
{
    // Tests only: a query with no address (HS-12), while the row is still
    // offered (the check at start asks for "tick").
    if (qEnvironmentVariableIsSet("TICKTOCK_HOMESEARCH_TEST_NO_WEB_ADDRESS") && query != QLatin1String("tick")) {
        return {};
    }
#ifdef TICKTOCK_HOMESEARCH_HAS_KIO
    KUriFilterData data(query);
    if (KUriFilter::self()->filterSearchUri(data, KUriFilter::NormalTextFilter)) {
        return data.uri();
    }
#else
    Q_UNUSED(query)
#endif
    return {};
}

/// Whether the web row can be offered. Asked once: the lookup loads its
/// filters and reads their settings, too slow for every arrangement.
bool hasWebSearch()
{
    static const bool has = !webSearchUrl(u"tick"_s).isEmpty();
    return has;
}

/// The icon a row shows: KRunner's, or when the theme lacks it a generic one
/// for its source, as the home pie does for an app (HS-20).
QString shownIcon(const QString &name, Source source)
{
    if (!name.isEmpty() && (QDir::isAbsolutePath(name) ? QFile::exists(name) : QIcon::hasThemeIcon(name))) {
        return name;
    }
    switch (source) {
    case Source::Apps:
    case Source::OpenWith:
        return u"application-x-executable"_s;
    case Source::Windows:
        return u"window"_s;
    case Source::Files:
        return u"text-x-generic"_s;
    case Source::Web:
        return u"tt-search"_s;
    case Source::Other: // another runner's result (a D-Bus runner's)
        return u"system-run"_s;
    default:
        return name;
    }
}

/// What a row says it is (plates pp. 59 to 62); other sources keep KRunner's
/// own line.
QString shownSubtext(const Result &r, const QString &targetNoun)
{
    const QString own = q(r.subtext);
    const auto with = [&own](const QString &what) {
        return own.isEmpty() ? what : what + u" · "_s + own;
    };
    switch (r.source) {
    case Source::Apps:
        // An app itself; an app's action (a global shortcut's) keeps its keys.
        return r.category == "Global Shortcuts" && !own.isEmpty() ? own : u"Application"_s;
    case Source::Shell:
        return with(u"Slice"_s);
    case Source::Target:
        return with(targetNoun.isEmpty() ? u"Slice of this pie"_s : u"Slice of this %1's pie"_s.arg(targetNoun));
    case Source::Windows: {
        const auto desktop = QRegularExpression(u"(\\d+)$"_s).match(own);
        return desktop.hasMatch() ? u"Open window · desktop "_s + desktop.captured(1) : u"Open window"_s;
    }
    case Source::Answers:
        if (r.category.find("Calculator") != std::string::npos) {
            return u"Calculator"_s;
        }
        if (r.category.find("Unit") != std::string::npos) {
            return u"Unit conversion"_s;
        }
        return own;
    default:
        return own;
    }
}
} // namespace

SearchController::SearchController(QObject *parent)
    : QObject(parent)
{
    m_rebuild.setSingleShot(true);
    m_rebuild.setInterval(20); // KRunner's runners answer one by one: one list for the burst
    connect(&m_rebuild, &QTimer::timeout, this, &SearchController::rebuild);
    m_askAgain.setSingleShot(true);
    m_askAgain.setInterval(600);
    connect(&m_askAgain, &QTimer::timeout, this, &SearchController::askAgain);
}

SearchController::~SearchController() = default;

void SearchController::prepare()
{
    ensureModel(); // the model loads the plugins at the event loop's next turn
}

void SearchController::allowConverter()
{
    if (m_withoutConverter && m_model->runnerManager() == m_withoutConverter) {
        m_withoutConverter->setAllowedRunners({});
        m_asksLeft = 4; // 2.4 s: a question like "7zip" never gets an answer
    }
    m_withoutConverter = nullptr;
}

void SearchController::askAgain()
{
    if (!m_session.active() || m_asksLeft <= 0) {
        return;
    }
    for (const Group &g : m_session.arrangement().groups) {
        for (const Result &r : g.results) {
            if (r.source == Source::Answers) {
                m_asksLeft = 0; // it knows
                return;
            }
        }
    }
    --m_asksLeft;
    // The same words are "searching for this already": forgotten first. What
    // is shown stays until the answers are there, as with every key.
    KRunner::RunnerManager *manager = m_model->runnerManager();
    manager->reset();
    manager->launchQuery(m_model->queryString());
    m_askAgain.start();
}

void SearchController::ensureModel()
{
    if (m_model) {
        return;
    }
    // KRunner's own model with KRunner's own configuration (krunnerrc), so the
    // overlay finds what KRunner finds (README, "Done when").
    m_model = std::make_unique<KRunner::ResultsModel>();
    // The list only narrows: a plugin switched off in KRunner's settings
    // stays off. Set before the model loads anything (prepare()).
    QStringList others;
    for (const KPluginMetaData &plugin : KRunner::RunnerManager::runnerMetaDataList()) {
        if (plugin.pluginId() != "unitconverter"_L1 && plugin.pluginId() != "krunner_unitconverter"_L1) {
            others << plugin.pluginId();
        }
    }
    if (!others.isEmpty()) { // an empty list allows every plugin
        m_withoutConverter = m_model->runnerManager();
        m_withoutConverter->setAllowedRunners(others);
    }
    connect(m_model.get(), &QAbstractItemModel::modelReset, this, &SearchController::scheduleRebuild);
    connect(m_model.get(), &QAbstractItemModel::layoutChanged, this, &SearchController::scheduleRebuild);
    connect(m_model.get(), &QAbstractItemModel::rowsInserted, this, &SearchController::scheduleRebuild);
    connect(m_model.get(), &QAbstractItemModel::rowsRemoved, this, &SearchController::scheduleRebuild);
    connect(m_model.get(), &QAbstractItemModel::dataChanged, this, &SearchController::scheduleRebuild);
    connect(m_model.get(), &KRunner::ResultsModel::queryingChanged, this, &SearchController::queryingChanged);
}

bool SearchController::isSearchKey(const QString &text, int modifiers) const
{
    if (Qt::KeyboardModifiers(modifiers) & quickSelectModifiers) {
        return false;
    }
    // A path's first character starts it too, so "/etc" and "~/Maps" keep
    // their slash and tilde (LW-79; no input row binds them).
    return !text.isEmpty() && (text.at(0).isLetterOrNumber() || text.at(0) == u'/' || text.at(0) == u'~');
}

QString SearchController::combination(int key, int modifiers) const
{
    const QString out = QKeySequence(QKeyCombination(Qt::KeyboardModifiers(modifiers), Qt::Key(key))).toString(QKeySequence::PortableText);
    qCDebug(lcSearch) << "quick-select" << out;
    return out;
}

void SearchController::start(const QString &text, const QString &targetLabel, const QString &targetMenu, const QStringList &targetUrls)
{
    m_target.reset();
    m_targetUrls = targetUrls;
    m_openWith = targetLabel.isEmpty() ? std::vector<OpenWithApp>() : appsForUrls(targetUrls);
    if (!targetMenu.isEmpty()) {
        const auto r = ticktock::pieengine::readMenu(s(targetMenu));
        if (r.menu) {
            m_target = *r.menu;
        } else {
            qWarning("SearchController: the target's menu was refused: %s", r.errors.empty() ? "" : r.errors.front().c_str());
        }
    }
    m_session.start(s(text), s(targetLabel));
    runQuery();
}

void SearchController::reset()
{
    // Always notify: Esc and Backspace have already ended the session by the
    // time the overlay resets, and QML must still see it go.
    m_session.reset();
    m_target.reset();
    m_targetUrls.clear();
    m_openWith.clear();
    m_groups.clear();
    m_rebuild.stop();
    if (m_model) {
        m_model->clear();
    }
    Q_EMIT groupsChanged();
    Q_EMIT selectionChanged();
    Q_EMIT changed();
}

void SearchController::runQuery()
{
    ensureModel();
    const QString query = q(m_session.query());
    if (couldConvert(query)) {
        allowConverter();
    }
    m_model->setQueryString(query);
    if (m_asksLeft > 0 && couldConvert(query)) {
        m_askAgain.start();
    } else {
        m_askAgain.stop();
    }
    rebuild(); // the shell's own slices answer at once; KRunner's follow
}

void SearchController::scheduleRebuild()
{
    if (m_session.active()) {
        m_rebuild.start();
    }
}

QString SearchController::appForWindow(const QString &windowId)
{
    if (windowId.isEmpty() || !m_windowInfo) {
        return {};
    }
    if (auto it = m_windowApps.constFind(windowId); it != m_windowApps.constEnd()) {
        return *it;
    }
    // Asked once, without waiting: until KWin answers the window has no app,
    // and ranks as KRunner put it; the answer arranges the results again.
    m_windowApps.insert(windowId, QString());
    QMetaObject::invokeMethod(m_windowInfo, "lookUpWindow", Qt::QueuedConnection, Q_ARG(QString, windowId));
    return {};
}

void SearchController::onDesktopFileFound(const QString &windowId, const QString &desktopFile)
{
    m_windowApps.insert(windowId, desktopFile);
    if (!desktopFile.isEmpty()) {
        scheduleRebuild();
    }
}

void SearchController::rebuild()
{
    if (!m_session.active()) {
        return;
    }
    const std::string query = m_session.query();
    std::vector<Result> ranked;

    // A context pie's own actions first (rule 2.48), while the chip is there.
    if (m_target && m_session.hasChip()) {
        for (Result &r : searchMenu(*m_target, query, Source::Target)) {
            ranked.push_back(std::move(r));
        }
    }
    // Then the apps that open its files (rule 2.48's chip; "Open with").
    if (m_session.hasChip()) {
        for (Result &r : searchOpenWith(m_openWith, query)) {
            ranked.push_back(std::move(r));
        }
    }

    // KRunner's results, in KRunner's order.
    if (m_model && !query.empty() && QString::fromStdString(query) == m_model->queryString()) {
        for (int row = 0; row < m_model->rowCount(); ++row) {
            const QModelIndex i = m_model->index(row, 0);
            const KRunner::QueryMatch m = m_model->getQueryMatch(i);
            Result r;
            const std::string runner = m.runner() ? s(m.runner()->id()) : std::string();
            r.category = s(i.data(KRunner::ResultsModel::CategoryRole).toString());
            r.source = sourceOfRunner(runner, r.category);
            r.text = s(i.data(Qt::DisplayRole).toString());
            if (r.text.empty()) {
                continue; // a match with no title (a window KWin has not named yet) is no row (LW-64)
            }
            r.subtext = s(i.data(KRunner::ResultsModel::SubtextRole).toString());
            r.icon = s(shownIcon(m.iconName(), r.source));
            r.categoryRelevance = i.data(KRunner::ResultsModel::CategoryRelevanceRole).toDouble();
            r.relevance = i.data(KRunner::ResultsModel::RelevanceRole).toDouble();
            r.enabled = i.data(KRunner::ResultsModel::EnabledRole).toBool();
            r.sourceRow = row;
            r.id = s(m.id());
            if (r.source == Source::Windows) {
                r.appId = s(appForWindow(q(windowIdFromMatchId(s(m.id())))));
            } else {
                r.appId = appIdFromMatchData(s(m.data().toString()));
            }
            // The result itself first, as "Open" (plate p. 63).
            if (!m.actions().isEmpty()) {
                r.actions.push_back("Open");
                r.actionIcons.push_back("tt-open"); // the icon set's Open (edition 5.17, p. 18)
            }
            for (const KRunner::Action &a : m.actions()) {
                r.actions.push_back(s(a.text()));
                r.actionIcons.push_back(s(a.iconSource()));
            }
            ranked.push_back(std::move(r));
        }
    }

    // The shell's own slices (rule 2.45); its apps are KRunner's to find.
    if (m_shell) {
        for (Result &r : searchMenu(*m_shell, query, Source::Shell, {actions::LaunchApp})) {
            ranked.push_back(std::move(r));
        }
    }

    // The web comes last, offered even when no runner does (plates pp. 59,
    // 60), but never alone: Enter right after typing, before anything has
    // answered, must not open the browser.
    if (!ranked.empty() && std::none_of(ranked.begin(), ranked.end(), [](const Result &r) {
            return r.source == Source::Web;
        })
        && hasWebSearch()) {
        Result web;
        web.source = Source::Web;
        web.text = s(u"Search the web for “%1”"_s.arg(q(query)));
        web.subtext = "Default search engine";
        web.icon = "tt-search";
        web.actionType = webSearchType;
        web.actionArgs = {{"query", query}};
        ranked.push_back(std::move(web));
    }

    m_session.setArrangement(arrange(std::move(ranked), query));

    const Arrangement &a = m_session.arrangement();
    const QVariantList before = std::move(m_groups);
    m_groups.clear();
    // The headings of the plates: "Best match" over the best row, each
    // source's own over the rest of its rows, and under an answer one "Also"
    // over everything else (p. 61). A context pie's own actions are headed by
    // its target's name (p. 62).
    const bool answered = a.hasBest() && a.groups.front().source == Source::Answers;
    bool also = false;
    // Each row's name for the overlay, the same from key to key while the
    // result is there, so that its row and its icon stay: the runner's match
    // or the slice's path; a number behind it where two are alike.
    QHash<QString, int> keys;
    const auto keyOf = [&keys](const Result &res) {
        QString key = QString::number(int(res.source)) + u'/';
        if (!res.path.empty()) {
            for (const std::string &id : res.path) {
                key += q(id) + u'/';
            }
        } else {
            key += q(res.id.empty() ? (res.source == Source::Web ? std::string("web") : res.text) : res.id);
        }
        const int n = keys[key]++;
        return n == 0 ? key : key + u'#' + QString::number(n);
    };
    for (std::size_t g = 0; g < a.groups.size(); ++g) {
        const Group &group = a.groups[g];
        const QString title = group.source == Source::Target && m_session.hasChip() ? q(m_session.target()) : q(group.title);
        QVariantList rows;
        for (std::size_t r = 0; r < group.results.size(); ++r) {
            const Result &res = group.results[r];
            const bool best = g == 0 && r == 0 && a.hasBest();
            QString heading;
            if (best && group.source == Source::Target) {
                heading = title; // the file's own action first, headed by its name (p. 62)
            } else if (best) {
                heading = u"Best match"_s;
            } else if (answered) {
                heading = also ? QString() : u"Also"_s;
                also = true;
            } else if (r == (g == 0 && a.hasBest() ? 1u : 0u) && !(g == 0 && a.hasBest() && group.source == Source::Target)) {
                heading = title;
            }
            QStringList actions;
            for (const std::string &l : res.actions) {
                actions << q(l);
            }
            QStringList actionIcons;
            for (const std::string &l : res.actionIcons) {
                actionIcons << q(l);
            }
            QString text = q(res.text);
            const bool answer = best && res.source == Source::Answers;
            if (answer && !text.startsWith(u'=') && res.category.find("Calculator") != std::string::npos) {
                text.prepend(u"= "_s);
            }
            rows << QVariantMap{{u"key"_s, keyOf(res)},
                                {u"text"_s, text},
                                {u"subtext"_s, shownSubtext(res, m_targetNoun)},
                                {u"icon"_s, q(res.icon)},
                                {u"shortcut"_s, q(res.shortcut)},
                                {u"heading"_s, heading},
                                {u"best"_s, best},
                                {u"sliceId"_s, res.path.size() == 1 ? q(res.path.front()) : QString()},
                                {u"answer"_s, answer},
                                {u"enabled"_s, res.enabled},
                                {u"actions"_s, actions},
                                {u"actionIcons"_s, actionIcons}};
        }
        m_groups << QVariantMap{{u"title"_s, title}, {u"source"_s, int(group.source)}, {u"rows"_s, rows}};
    }
    qCDebug(lcSearch).noquote() << "query" << q(query) << "\n" << describe();
    if (before != m_groups) {
        Q_EMIT groupsChanged();
    }
    Q_EMIT selectionChanged();
    Q_EMIT changed();
}

bool SearchController::keyPressed(int key, const QString &text, int modifiers)
{
    if (!m_session.active()) {
        return false;
    }
    const auto mods = Qt::KeyboardModifiers(modifiers);
    qCDebug(lcSearch) << "key" << Qt::Key(key) << text << mods;
    Key k;
    // Three Ctrl combinations edit the field (HS-17, the maintainer's
    // decision): paste, delete a word, select all. Every other combination
    // with Ctrl, Alt or Meta stays a quick-select for the pie (rule 2.44).
    if ((mods & ~(Qt::KeypadModifier | Qt::ShiftModifier)) == Qt::ControlModifier
        && (key == Qt::Key_V || key == Qt::Key_Backspace || key == Qt::Key_A)) {
        if (key == Qt::Key_V) {
            const QClipboard *clipboard = QGuiApplication::clipboard();
            // One line: a pasted line break or tab is a space.
            QString text = clipboard ? clipboard->text().simplified() : QString();
            k.kind = Key::Text;
            k.text = s(text);
        } else {
            k.kind = key == Qt::Key_A ? Key::SelectAll : Key::DeleteWord;
        }
        applyKey(k);
        return true;
    }
    if (mods & quickSelectModifiers) {
        return false; // a quick-select for the pie (rule 2.44)
    }
    switch (key) {
    case Qt::Key_Backspace:
        k.kind = Key::Backspace;
        break;
    case Qt::Key_Escape:
        k.kind = Key::Escape;
        break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        k.kind = Key::Enter;
        break;
    case Qt::Key_Up:
        k.kind = Key::Up;
        break;
    case Qt::Key_Down:
        k.kind = Key::Down;
        break;
    case Qt::Key_Tab:
        k.kind = (mods & Qt::ShiftModifier) ? Key::BackTab : Key::Tab;
        break;
    case Qt::Key_Backtab:
        k.kind = Key::BackTab;
        break;
    case Qt::Key_Left:
        k.kind = Key::Left;
        break;
    case Qt::Key_Right:
        k.kind = Key::Right;
        break;
    default:
        if (text.isEmpty() || !text.at(0).isPrint()) {
            return true; // held by the pie (rule 1.11), does nothing
        }
        k.kind = Key::Text;
        k.text = s(text);
        break;
    }
    applyKey(k);
    return true;
}

void SearchController::applyKey(const Key &k)
{
    const bool selectedAll = m_session.allSelected();
    apply(m_session.key(k));
    if (m_session.active() && m_session.allSelected() != selectedAll) {
        Q_EMIT selectionChanged();
    }
}

bool SearchController::allSelected() const
{
    return m_session.active() && m_session.allSelected();
}

void SearchController::activate(int group, int row)
{
    if (group >= 0 && row >= 0) {
        apply(m_session.activate(std::size_t(group), std::size_t(row)));
    }
}

void SearchController::runAction(int action)
{
    apply(m_session.activateAction(action));
}

bool SearchController::requestAppContext(int group, int row, qreal x, qreal y)
{
    const auto &groups = m_session.arrangement().groups;
    if (group < 0 || row < 0 || std::size_t(group) >= groups.size() || std::size_t(row) >= groups[group].results.size()) {
        return false;
    }
    const Result &r = groups[group].results[row];
    if ((r.source != Source::Apps && r.source != Source::OpenWith) || r.appId.empty()) {
        qCDebug(lcSearch) << "no app pie for" << q(r.text) << q(sourceTitle(r.source));
        return false;
    }
    qCDebug(lcSearch) << "app pie for" << q(r.appId) << x << y;
    Q_EMIT appContextRequested(q(r.appId), x, y);
    return true;
}

bool SearchController::requestSelectedAppContext(qreal x, qreal y)
{
    return requestAppContext(int(m_session.selectedGroup()), int(m_session.selectedRow()), x, y);
}

void SearchController::restore()
{
    if (m_session.active()) {
        apply(m_session.key({Key::Escape, {}}));
    }
}

void SearchController::apply(const Outcome &o)
{
    switch (o.kind) {
    case Outcome::None:
        return;
    case Outcome::Moved:
        // Only the selection moved: the rows stay as they are (no new
        // arrangement, no new delegates).
        Q_EMIT selectionChanged();
        return;
    case Outcome::QueryChanged:
        runQuery();
        return;
    case Outcome::RestorePie:
        reset();
        Q_EMIT restoreRequested();
        return;
    case Outcome::CopyAnswer: {
        const QString text = q(o.result->text);
        if (QClipboard *c = QGuiApplication::clipboard()) {
            c->setText(text);
        }
        reset();
        Q_EMIT answerCopied(text);
        Q_EMIT chosen();
        Q_EMIT closeRequested();
        return;
    }
    case Outcome::Run:
        break;
    }

    const Result &r = *o.result;
    if (r.actionType == webSearchType) {
        const QString query = q(r.actionArgs.at("query"));
        const QString group = q(sourceTitle(r.source));
        const QString text = q(r.text);
        // No address for this query (no search engine for it): the overlay
        // stays, rather than closing on nothing (HS-12).
        const QUrl url = webSearchUrl(query);
        if (url.isEmpty()) {
            qCWarning(lcSearch) << "no web search address for" << query;
            return;
        }
        reset();
        QDesktopServices::openUrl(url);
        Q_EMIT ran(group, text);
        Q_EMIT chosen();
        Q_EMIT closeRequested();
        return;
    }
    if (r.source == Source::Shell || r.source == Source::Target) {
        QStringList path;
        for (const std::string &p : r.path) {
            path << q(p);
        }
        if (r.actionType.empty()) {
            // A ring of the home pie: the pie comes back, open there (LW-57).
            reset();
            Q_EMIT submenuRequested(path);
            return;
        }
        QVariantMap args;
        for (const auto &[k, v] : r.actionArgs) {
            args.insert(q(k), q(v));
        }
        reset();
        Q_EMIT sliceRequested(path, q(r.actionType), args);
        Q_EMIT chosen();
        Q_EMIT closeRequested();
        return;
    }
    if (r.source == Source::OpenWith) {
        const QString app = q(r.appId);
        const QStringList urls = m_targetUrls;
        qCDebug(lcSearch) << "open with" << app << urls;
        reset();
        Q_EMIT openWithRequested(app, urls);
        Q_EMIT chosen();
        Q_EMIT closeRequested();
        return;
    }
    // KRunner's rows move as its runners answer, and the list shown is up to
    // 20 ms behind them: run the match that was shown, found by its id, never
    // whatever is at its old row now.
    const QModelIndex i = modelIndexOf(r);
    if (!i.isValid()) {
        qCWarning(lcSearch) << "the chosen result is gone from KRunner's model:" << q(r.text);
        scheduleRebuild();
        return;
    }
    // Action 0 is our "Open": the result itself.
    const bool ok = o.action > 0 ? m_model->runAction(i, o.action - 1) : m_model->run(i);
    const QString group = q(sourceTitle(r.source));
    const QString text = q(r.text);
    qCDebug(lcSearch) << "ran" << group << text << q(r.id) << ok;
    reset();
    Q_EMIT ran(group, text);
    Q_EMIT chosen();
    Q_EMIT closeRequested();
}

QModelIndex SearchController::modelIndexOf(const Result &r) const
{
    if (!m_model) {
        return {};
    }
    const auto matches = [&](int row) {
        const QModelIndex i = m_model->index(row, 0);
        if (!r.id.empty()) {
            return m_model->getQueryMatch(i).id() == q(r.id);
        }
        return i.data(Qt::DisplayRole).toString() == q(r.text) && i.data(KRunner::ResultsModel::SubtextRole).toString() == q(r.subtext);
    };
    // Where it was first: most often it has not moved.
    if (r.sourceRow >= 0 && r.sourceRow < m_model->rowCount() && matches(r.sourceRow)) {
        return m_model->index(r.sourceRow, 0);
    }
    for (int row = 0; row < m_model->rowCount(); ++row) {
        if (matches(row)) {
            return m_model->index(row, 0);
        }
    }
    return {};
}

QString SearchController::describe() const
{
    QStringList lines;
    for (const Group &g : m_session.arrangement().groups) {
        for (const Result &r : g.results) {
            lines << q(g.title) + u'\t' + q(r.text) + u'\t' + q(r.subtext) + u'\t' + q(r.category);
        }
    }
    return lines.join(u'\n');
}

QObject *SearchController::resultsModel()
{
    ensureModel();
    return m_model.get();
}

bool SearchController::active() const
{
    return m_session.active();
}
QString SearchController::query() const
{
    return q(m_session.query());
}
QString SearchController::chip() const
{
    return q(m_session.target());
}
int SearchController::selectedGroup() const
{
    return m_session.active() && m_session.selected() ? int(m_session.selectedGroup()) : -1;
}
int SearchController::selectedRow() const
{
    return m_session.active() && m_session.selected() ? int(m_session.selectedRow()) : -1;
}
int SearchController::selectedIndex() const
{
    return m_session.active() ? m_session.selectedIndex() : -1;
}
bool SearchController::actionsShown() const
{
    return m_session.active() && m_session.actionsShown();
}
int SearchController::actionIndex() const
{
    return actionsShown() ? m_session.actionIndex() : -1;
}
QVariantList SearchController::groups() const
{
    return m_session.active() ? m_groups : QVariantList();
}
QString SearchController::bestText() const
{
    const Result *b = m_session.arrangement().best();
    return m_session.active() && b ? q(b->text) : QString();
}
int SearchController::resultCount() const
{
    return m_session.active() ? int(m_session.arrangement().size()) : 0;
}
bool SearchController::querying() const
{
    return m_model && m_model->querying();
}
QString SearchController::shellMenu() const
{
    return m_shellJson;
}
void SearchController::setShellMenu(const QString &json)
{
    if (json == m_shellJson) {
        return;
    }
    m_shellJson = json;
    m_shell.reset();
    if (!json.isEmpty()) {
        const auto r = ticktock::pieengine::readMenu(s(json));
        if (r.menu) {
            m_shell = *r.menu;
        } else {
            qWarning("SearchController: the shell menu was refused: %s", r.errors.empty() ? "" : r.errors.front().c_str());
        }
    }
    Q_EMIT shellMenuChanged();
}
QObject *SearchController::windowInfo() const
{
    return m_windowInfo;
}
void SearchController::setWindowInfo(QObject *info)
{
    if (info != m_windowInfo) {
        if (m_windowInfo) {
            disconnect(m_windowInfo, nullptr, this, nullptr);
        }
        m_windowInfo = info;
        m_windowApps.clear();
        if (info && info->metaObject()->indexOfSignal("desktopFileFound(QString,QString)") >= 0) {
            connect(info, SIGNAL(desktopFileFound(QString, QString)), this, SLOT(onDesktopFileFound(QString, QString)));
        }
        Q_EMIT windowInfoChanged();
    }
}

#include "moc_searchcontroller.cpp"
