// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// tick-tock-home: the home pie and its search overlay (milestone M3; plan
// section 5.3). Meta opens the home pie at the pointer (artbook rule 1.2),
// taking over from tick-tock-input's first-test window list.
//
// Meta and the pointer position come as in the first test: a KWin script
// (kwinscript/, JavaScript, no compiled plugin) registers Meta as a global
// shortcut, reads workspace.cursorPos and calls SummonAt(x, y) over D-Bus.
// Other components open the same home pie from their own widgets with
// SummonAnchored (The Timepiece's clock: an anchored, hubless fan); whatever
// is chosen runs here either way, so this app is the one owner of the home
// menu and its actions (docs/status.md, Interfaces).
//
// The host finds what the home pie shows (installed apps through KService,
// favorites, which power actions the session allows) and runs what is chosen:
// apps through KIO, the power actions through Plasma's session management,
// the Table through KWin. Everything the pie and the overlay decide is in the
// core and the renderer.
//
// This is a host for the home pie on its own. Where the final pie host lives
// (one process for every pie, or one per component) is open
// (tick-tock-pie-engine, open point 10).

#include "clipboardservice.h"
#include "homesettings.h"
#include "kdemenu.h"
#include "plasmafavorites.h"
#include "settingsmigration.h"
#include "shortcutowner.h"

#include <homemenu.h>
#include <menuformat.h>

#include <KApplicationTrader>
#include <KIO/ApplicationLauncherJob>
#include <KIO/CommandLauncherJob>
#include <KIO/OpenUrlJob>
#include <KService>
#include <KServiceAction>
#include <KSharedConfig>
#include <KSycoca>
#include <KWindowSystem>
#include <LayerShellQt/Window>
#include <sessionmanagement.h>

#ifdef TICKTOCK_HOME_HAS_KCRASH
#include <KCrash>
#include <crashguard.h> // TickTock::CrashGuard, the engine's shared one (SH-C2)
#endif

#ifdef TICKTOCK_HOME_HAS_ACTIVITIES_STATS
#include <PlasmaActivities/Stats/ResultSet>
#include <PlasmaActivities/Stats/Terms>
#endif

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QProcess>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusContext>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QElapsedTimer>
#include <QEventLoop>
#include <optional>
#include <QKeyEvent>
#include <QMutex>
#include <QApplication>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QScreen>
#include <QSocketNotifier>
#include <QThread>
#include <QTimer>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <functional>
#include <memory>
#include <sys/socket.h>
#include <unistd.h>
#include <utility>

using namespace Qt::StringLiterals;
using namespace ticktock::homesearch;

namespace
{
// PLACEHOLDER: the favorites a new person starts with, until tick-tock-themes
// edits Favorites (case study p. 38) and the settings storage is chosen (plan
// section 10). Only the installed ones are used.
/// Recently used app ids, most recent first, from Plasma's activity history
/// in the current activity, as Kickoff's recent apps read it: KIO records
/// each launch as the resource "applications:<desktop id>". Empty when this
/// build cannot read it (`known` false).
std::vector<std::string> recentApps(bool &known)
{
    std::vector<std::string> out;
#ifdef TICKTOCK_HOME_HAS_ACTIVITIES_STATS
    namespace Stats = KActivities::Stats;
    using namespace KActivities::Stats::Terms;
    known = true;
    const Stats::ResultSet results(Stats::Query(UsedResources) | RecentlyUsedFirst | Agent::any() | Type::any() | Activity::current()
                                   | Url::startsWith(u"applications:"_s) | Limit(int(ticktock::homesearch::RecentAppsShown) * 4));
    for (const Stats::ResultSet::Result &result : results) {
        QString id = result.resource().mid(int(qstrlen("applications:")));
        if (id.endsWith(".desktop"_L1)) {
            id.chop(8);
        }
        if (!id.isEmpty()) {
            out.push_back(id.toStdString());
        }
    }
#else
    known = false;
#endif
    return out;
}

/// Whether this process's pie is still the session's open pie: it owns
/// org.ticktock.ActivePie, which a newer pie takes before its surface shows
/// (tick-tock-pie-engine docs/one-pie.md). Without a session bus, it is.
bool ownsActivePie()
{
    const QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || !bus.interface()) {
        return true;
    }
    const QDBusReply<QString> owner = bus.interface()->serviceOwner(u"org.ticktock.ActivePie"_s);
    return owner.isValid() && owner.value() == bus.baseService();
}

/// Activates the pie's surface again. QWindow::requestActivate() goes through
/// layer-shell-qt, which asks KWin for an activation token only once the app
/// has had a press or a key of its own: a pie summoned by a shortcut or over
/// D-Bus has had none, and nothing was asked. KWindowSystem activates the
/// surface with no token, which KWin grants a full-screen overlay surface
/// from Plasma 6.6 on. Both are asked: the token still counts with an older
/// KWin.
void takeKeyboardBack(QWindow *window)
{
    window->requestActivate();
    KWindowSystem::activateWindow(window);
}

/// What KWin knows the pie's surface by: the kind of window it is. KWin's
/// "Scale" effect, on by default, grows every ordinary window from 80 % about
/// its middle as it opens; our surface is the whole screen, so a pie near an
/// edge or a corner would slide in from the middle of the screen. A scope KWin
/// does not know makes an ordinary window; "utility" is a kind that no
/// opening effect of KWin's animates, so the pie opens with only its theme's
/// own motion (maintainer decision, 2026-12-17). Other windows keep the effect.
const QString HomeScope = u"utility"_s;

/// The System Settings pages the home pie offers (KCM ids).
std::set<std::string> offeredSettingsModules()
{
    std::set<std::string> out{"kcm_networkmanagement", "kcm_kscreen", "kcm_pulseaudio", "kcm_lookandfeel"};
    for (const auto &entry : InputSettingsModules) {
        out.insert(entry[1]);
    }
    return out;
}

/// A menu's document, written again only when the menu is another one: the
/// comparison takes a fraction of the writing, and the search, which knows
/// the same text again, reads it only once.
class MenuDocument
{
public:
    const QString &of(ticktock::pieengine::Menu menu)
    {
        if (m_text.isEmpty() || menu != m_menu) {
            m_menu = std::move(menu);
            m_text = QString::fromStdString(ticktock::pieengine::writeMenu(m_menu, false));
        }
        return m_text;
    }

private:
    ticktock::pieengine::Menu m_menu;
    QString m_text;
};
} // namespace

/// What KWin knows about a window, for the overlay (an open window ranks
/// above its app: docs/status.md, "Check first").
class WindowInfo : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

    /// Asks KWin without waiting (HS-14: a blocking call per new window held
    /// the overlay's frame); desktopFileFound answers, with "" when KWin
    /// does not know.
    Q_INVOKABLE void lookUpWindow(const QString &windowId)
    {
        QDBusMessage call = QDBusMessage::createMethodCall(u"org.kde.KWin"_s, u"/KWin"_s, u"org.kde.KWin"_s, u"getWindowInfo"_s);
        call << windowId;
        auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call, 2000), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, windowId](QDBusPendingCallWatcher *w) {
            const QDBusPendingReply<QVariantMap> reply = *w;
            Q_EMIT desktopFileFound(windowId, reply.isValid() ? reply.value().value(u"desktopFile"_s).toString() : QString());
            w->deleteLater();
        });
    }

Q_SIGNALS:
    void desktopFileFound(const QString &windowId, const QString &desktopFile);
};

class HomeHost : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ticktock.Home")
    Q_PROPERTY(QString LastSummon READ lastSummon)
    Q_PROPERTY(QString LastAction READ lastAction)
    Q_PROPERTY(bool IsOpen READ isOpen)
    Q_PROPERTY(bool WindowVisible READ windowVisible)
    Q_PROPERTY(bool HasKeyboard READ hasKeyboard)
    Q_PROPERTY(bool SearchActive READ searchActive)
    Q_PROPERTY(QString Query READ query)
    Q_PROPERTY(QString BestMatch READ bestMatch)
    Q_PROPERTY(QString Results READ results)
    Q_PROPERTY(int SelectedResult READ selectedResult)
    Q_PROPERTY(QString AimedLabel READ aimedLabel)
    Q_PROPERTY(QString HubDescription READ hubDescription)
    Q_PROPERTY(int Depth READ depth)
    Q_PROPERTY(QString Control READ control)
    Q_PROPERTY(QString ReelMore READ reelMore)
    Q_PROPERTY(QString ControlInput READ controlInput)
    Q_PROPERTY(QString PieShape READ pieShape)
    Q_PROPERTY(QString Zoom READ zoom)
    Q_PROPERTY(QString Shortcuts READ shortcuts)
    Q_PROPERTY(bool ShortcutsBlocked READ shortcutsBlocked)
    Q_PROPERTY(QString PieInput READ pieInput)
    Q_PROPERTY(QString LastClose READ lastClose)
    Q_PROPERTY(QString Music READ music)
    Q_PROPERTY(QString Surface READ surface)
    /// The clipboard history, for tests: "kept=N secrets=S files=F open=0|1"
    /// (counts only: never what was copied).
    Q_PROPERTY(QString Clipboard READ clipboardState)

public:
    HomeHost(QQuickWindow *window, QObject *root)
        : m_window(window)
        , m_root(root)
        , m_controller(root->property("controller").value<QObject *>())
        , m_input(root->property("input").value<QObject *>())
        , m_search(root->property("search").value<QObject *>())
        , m_dryRun(qEnvironmentVariableIntValue("TICKTOCK_HOME_DRY_RUN") == 1)
    {
        m_search->setProperty("windowInfo", QVariant::fromValue<QObject *>(&m_windowInfo));
        connect(m_input, SIGNAL(summonRequested(QString, qreal, qreal, bool, int)), this, SLOT(onSummonRequested(QString, qreal, qreal, bool, int)));
        connect(m_controller, SIGNAL(activated(QStringList, QString, QVariantMap)), this, SLOT(run(QStringList, QString, QVariantMap)));
        connect(root, SIGNAL(pieCloseFinished()), this, SLOT(onCloseFinished()));
        // An open pie keeps the keyboard (rule 1.11). Its surface is a
        // "utility" window (HomeScope), which KWin leaves out of its focus
        // chain: when KWin picks a window to focus anew (the activity or the
        // virtual desktop changed under the open pie), it leaves none
        // focused, and keys would reach nothing. A window that opens while
        // the pie is up is activated by KWin, keyboard and all. The pie asks
        // for the focus back, unless a newer pie took over; once it closes,
        // KWin activates that window again. Keys typed before KWin gives it
        // back are lost, so nothing of ours may cause such a change while a
        // pie is open (startActivityManager()).
        connect(m_window, &QWindow::activeChanged, this, [this] {
            if (!m_window->isActive() && m_window->isVisible() && isOpen() && !m_warming && ownsActivePie()) {
                qInfo("tick-tock-home: the open pie lost the keyboard; asking for it back");
                takeKeyboardBack(m_window);
            }
        });
        connect(m_search, SIGNAL(sliceRequested(QStringList, QString, QVariantMap)), this, SLOT(run(QStringList, QString, QVariantMap)));
        connect(m_search, SIGNAL(ran(QString, QString)), this, SLOT(onSearchRan(QString, QString)));
        connect(m_search, SIGNAL(answerCopied(QString)), this, SLOT(onAnswerCopied(QString)));
        connect(m_search, SIGNAL(appContextRequested(QString, qreal, qreal)), this, SLOT(showAppActionsFromSearch(QString, qreal, qreal)));
        connect(root, SIGNAL(appContextRequested(QString, double, double)), this, SLOT(showAppActions(QString, qreal, qreal)));
        connect(root, SIGNAL(contextReopenRequested(double, double)), this, SLOT(reopenContext(qreal, qreal)));
        connect(root, SIGNAL(clipboardMoreRequested(int, double, double)), this, SLOT(showClipboardEntry(int, qreal, qreal)));
        // A player opens or goes: the Music slice of an open pie changes.
        m_media = root->property("media").value<QObject *>();
        if (m_media) {
            connect(m_media, SIGNAL(changed()), this, SLOT(updateMusic()));
        }
        // While a pie is open, global shortcuts are blocked (ShortcutOwner),
        // the KWin script's Meta too: Meta then comes to this window as a
        // plain key, and is seen here (HS-18).
        m_window->installEventFilter(this);
        m_openingDone.setSingleShot(true);
        connect(&m_openingDone, &QTimer::timeout, this, &HomeHost::noteOpened);
        if (QObject *controls = root->property("controls").value<QObject *>()) {
            connect(controls, SIGNAL(changed()), this, SLOT(onOpeningChanged()));
        }
        connect(m_search, SIGNAL(changed()), this, SLOT(onOpeningChanged()));
        m_loadSearch.setSingleShot(true);
        m_loadSearch.setInterval(2000);
        connect(&m_loadSearch, &QTimer::timeout, this, &HomeHost::loadSearch);
        m_prepare.setSingleShot(true);
        m_prepare.setInterval(3000);
        connect(&m_prepare, &QTimer::timeout, this, [this] {
            if (!isOpen()) {
                prepareMenu();
            }
        });
        m_warmScale.setSingleShot(true);
        connect(&m_warmScale, &QTimer::timeout, this, &HomeHost::rehearse);
        // Plasma's launcher favorites changed (Kickoff's Add to Favorites, or
        // SetFavorite here): FavoritesChanged when the ring's apps did.
        for (const char *signal : {"ResourceLinkedToActivity", "ResourceUnlinkedFromActivity"}) {
            QDBusConnection::sessionBus().connect(u"org.kde.ActivityManager"_s, u"/ActivityManager/Resources/Linking"_s,
                                                  u"org.kde.ActivityManager.ResourcesLinking"_s, QString::fromLatin1(signal), this,
                                                  SLOT(onFavoriteLinked(QString, QString, QString)));
        }
        startActivityManager();
    }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == m_window && event->type() == QEvent::DevicePixelRatioChange) {
            // The compositor's scale for the output the surface is on
            // (wp_fractional_scale_v1's preferred scale) arrives after the
            // surface is shown.
            qInfo("tick-tock-home: the pie's surface is on %s, device pixel ratio %s", qPrintable(screenName()),
                  qPrintable(QString::number(m_window->devicePixelRatio())));
            if (m_scaleQuiet) {
                m_scaleQuiet->start(); // showWindow() waits for the burst to end
            }
            if (m_warmScale.isActive()) {
                m_warmScale.start(30); // so does warmUp()
            }
        }
        if (watched == m_window
            && (event->type() == QEvent::MouseButtonRelease || event->type() == QEvent::TouchEnd || event->type() == QEvent::TabletRelease
                || event->type() == QEvent::KeyPress)) {
            m_chosen.start(); // noteOpened() counts from here
        }
        if (watched == m_window && (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease)) {
            const auto *key = static_cast<QKeyEvent *>(event);
            const bool meta = key->key() == Qt::Key_Meta || key->key() == Qt::Key_Super_L || key->key() == Qt::Key_Super_R;
            if (key->isAutoRepeat()) {
                return false;
            }
            if (event->type() == QEvent::KeyPress) {
                m_metaArmed = meta; // any other key in between: a combination, not a tap
            } else if (meta && m_metaArmed) {
                m_metaArmed = false;
                // After the input layer has seen the release: if it closed
                // the pie itself, nothing is left to do.
                QTimer::singleShot(0, this, [this] {
                    if (isOpen()) {
                        closeForMeta();
                    }
                });
            }
        }
        return QObject::eventFilter(watched, event);
    }

    QString lastSummon() const
    {
        return m_lastSummon;
    }
    QString lastAction() const
    {
        return m_lastAction;
    }
    // Test hook: the control open in the pie's place ("reel"), or empty.
    QString control() const
    {
        QObject *controls = m_root->property("controls").value<QObject *>();
        return controls ? controls->property("activeType").toString() : QString();
    }
    /// Test hook: the input the controls were told is in use; "none" when
    /// the controls have no such property.
    QString controlInput() const
    {
        QObject *controls = m_root->property("controls").value<QObject *>();
        if (!controls || controls->metaObject()->indexOfProperty("input") < 0) {
            return u"none"_s;
        }
        return controls->property("input").toString();
    }
    /// Test hook: where the reel's More orbit is, global compositor
    /// coordinates ("x y"); empty with no reel or no orbit up, "none" when
    /// the controls have no More orbit.
    QString reelMore() const
    {
        QObject *controls = m_root->property("controls").value<QObject *>();
        if (!controls || controls->metaObject()->indexOfProperty("moreEnabled") < 0) {
            return u"none"_s;
        }
        QObject *reel = controls->property("reel").value<QObject *>();
        if (!reel || !reel->property("hasMore").toBool()) {
            return QString();
        }
        const QPointF at = reel->property("moreCenter").toPointF();
        const QRect screen = m_window->screen() ? m_window->screen()->geometry() : QRect();
        return u"%1 %2"_s.arg(screen.x() + qRound(at.x())).arg(screen.y() + qRound(at.y()));
    }
    bool isOpen() const
    {
        return m_controller->property("open").toBool();
    }
    // Test hook: the layer surface is shown for a pie (it holds the keyboard
    // while it is), not for the warm-up.
    bool windowVisible() const
    {
        return m_window->isVisible() && !m_warming;
    }
    // Test hook: the layer surface is the active window, the keyboard's.
    bool hasKeyboard() const
    {
        return m_window->isActive();
    }
    bool searchActive() const
    {
        return m_search->property("active").toBool();
    }
    QString query() const
    {
        return m_search->property("query").toString();
    }
    QString bestMatch() const
    {
        return m_search->property("bestText").toString();
    }
    QString results() const
    {
        QString out;
        QMetaObject::invokeMethod(m_search, "describe", Q_RETURN_ARG(QString, out));
        return out;
    }
    /// Test hook: the selected result's line in Results, counted from 0 (-1: none).
    int selectedResult() const
    {
        return m_search->property("selectedIndex").toInt();
    }
    QString aimedLabel() const
    {
        return m_controller->property("aimedIndex").toInt() >= 0 ? m_controller->property("hubLabel").toString() : QString();
    }
    /// Test hook: the hub's second line now, "← <target>" at rest when the home pie
    /// was opened from a context pie (SummonFromContext).
    QString hubDescription() const
    {
        return m_controller->property("hubDescription").toString();
    }
    int depth() const
    {
        return int(m_controller->property("levels").toList().size());
    }
    /// Test hook: "<form> <spanStart> <x>,<y> <hub|hubless>" of the first
    /// level, in the window's coordinates (forms: full, edge-fan, corner-fan,
    /// list, reel, control), and the window's screen.
    /// Test hook: who holds Meta and Meta+T, and our own shortcut
    /// (ShortcutOwner::describe).
    QString shortcuts() const
    {
        return ShortcutOwner().describe();
    }
    /// Test hook: the input the engine was told is in use (IN-1), and
    /// whether the input area is shown ("touch shown").
    QString pieInput() const
    {
        return m_controller->property("input").toString() + (m_input->property("visible").toBool() ? u" shown"_s : u" hidden"_s);
    }
    /// Test hook: why the home pie last closed ("chosen", "cancelled",
    /// "dismissed", "swap").
    /// Test hook: the output the pie's surface is on and its device pixel
    /// ratio ("DP-2 1.25").
    QString surface() const
    {
        return u"%1 %2"_s.arg(screenName()).arg(m_window->devicePixelRatio());
    }
    QString screenName() const
    {
        return m_window->screen() ? m_window->screen()->name() : u"none"_s;
    }
    /// Test hook: what the Music slice is now ("player", "app Elisa", "none").
    QString music() const
    {
        return musicState();
    }
    QString lastClose() const
    {
        return m_root->property("lastClose").toString();
    }
    /// Test hook: whether this app blocks global shortcuts now.
    bool shortcutsBlocked() const
    {
        return m_shortcutOwner && m_shortcutOwner->blocked();
    }
    void setShortcutOwner(ShortcutOwner *owner)
    {
        m_shortcutOwner = owner;
    }
    void setClipboard(ClipboardService *clipboard)
    {
        m_clipboard = clipboard;
    }
    /// Builds the home menu once at start, while nobody waits (HS-13): the
    /// first look at the apps (KService's cache), their icons (the icon
    /// theme's index), the activity history and the settings modules made the
    /// first Meta three to four times slower than the ones after it.
    void prewarm()
    {
        // KService's database rebuilt (kbuildsycoca, after an install, or the
        // first one of a new session's XDG paths): build the menu again now,
        // so the next summon is quick and the log says what Apps holds.
        if (!m_watchingSycoca) {
            m_watchingSycoca = true;
            connect(KSycoca::self(), &KSycoca::databaseChanged, this, [this] {
                qInfo("tick-tock-home: the app database changed; the home menu is built again");
                prewarm();
                m_prepare.start(); // and once more when the database has settled (InstalledApps)
                updateMusic(); // the default music app may be another
            });
        }
        QElapsedTimer clock;
        clock.start();
        const QString json = prepareMenu();
        qInfo("tick-tock-home: home menu ready in %lld ms (%lld characters)", clock.elapsed(), qlonglong(json.size()));
        if (!m_warmed) {
            m_warmed = true;
            warmUp(json);
            m_loadSearch.start();
        }
    }
    /// kactivitymanagerd, started now if it is not running. KWin picks a
    /// window to focus anew when the current activity changes, and also when
    /// kactivitymanagerd starts and KWin learns of the first activity; the
    /// open pie, a utility window, then loses the keyboard until it asks for
    /// it back, and keys typed in between reach nothing. A Plasma login
    /// starts kactivitymanagerd before anything of ours. Where it was not
    /// running, the first search started it (KRunner's runners), while the
    /// user typed: "lantern" became "laern". Asked here, with no pie open;
    /// the search's plugins load after the answer (loadSearch()).
    void startActivityManager()
    {
        QDBusMessage call = QDBusMessage::createMethodCall(u"org.freedesktop.DBus"_s, u"/org/freedesktop/DBus"_s, u"org.freedesktop.DBus"_s,
                                                           u"StartServiceByName"_s);
        call << u"org.kde.ActivityManager"_s << 0u;
        auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
            w->deleteLater();
            const QDBusPendingReply<uint> reply = *w;
            m_activitiesAnswered = true;
            if (reply.isError()) {
                qInfo("tick-tock-home: no activity manager: %s", qPrintable(reply.error().message()));
            } else {
                // DBUS_START_REPLY_SUCCESS 1, DBUS_START_REPLY_ALREADY_RUNNING 2
                qInfo("tick-tock-home: the activity manager %s", reply.value() == 1 ? "started" : "was running");
            }
        });
    }
    /// The search's plugins, once after start, the pie's warm-up over, no
    /// pie open and the activity manager there (startActivityManager()): a
    /// login's first search waited for them.
    void loadSearch()
    {
        if (isOpen() || m_warming || !m_activitiesAnswered) {
            m_loadSearch.start();
            return;
        }
        QElapsedTimer clock;
        clock.start();
        QMetaObject::invokeMethod(m_search, "prepare");
        // After the plugins, which KRunner loads at the next turn.
        QTimer::singleShot(0, this, [clock] {
            qInfo("tick-tock-home: the search is ready in %lld ms", clock.elapsed());
        });
    }
    /// Builds the menu and, with no pie open, lets the search read it, so a
    /// summon with nothing changed since finds both done.
    QString prepareMenu()
    {
        const QString json = m_document.of(currentHomeMenu());
        if (!isOpen()) {
            m_root->setProperty("homeMenu", json);
        }
        return json;
    }
    /// Test hook: the open pie's remembered-zoom key and its zoom ("home 1.25").
    QString zoom() const
    {
        return u"%1 %2"_s.arg(m_controller->property("activeZoomKey").toString()).arg(m_controller->property("zoom").toReal());
    }
    QString pieShape() const
    {
        const QVariantList levels = m_controller->property("levels").toList();
        if (levels.isEmpty()) {
            return {};
        }
        const QVariantMap l = levels.first().toMap();
        static const char *forms[] = {"full", "edge-fan", "corner-fan", "list", "reel", "control"};
        return u"%1 %2 %3,%4 %5 %6"_s.arg(QString::fromLatin1(forms[qBound(0, l.value(u"form"_s).toInt(), 5)]))
            .arg(l.value(u"spanStart"_s).toDouble())
            .arg(qRound(l.value(u"x"_s).toDouble()))
            .arg(qRound(l.value(u"y"_s).toDouble()))
            .arg(l.value(u"hubless"_s).toBool() ? u"hubless"_s : u"hub"_s)
            .arg(m_window->screen() ? m_window->screen()->name() : QString());
    }

Q_SIGNALS:
    /// The Favorites ring's apps, in order, after SetFavorite changed them.
    void FavoritesChanged(const QStringList &apps);
    /// The slice at `path` ("music") is now `item`, an item of the menu format
    /// as JSON: for the hosts that asked for HostMenu.
    void MenuItemChanged(const QString &path, const QString &item);

public Q_SLOTS:
    /// Meta+V, from the KWin script, with the pointer position (global
    /// compositor coordinates): the clipboard reel there, newest first
    /// (missing tools, line 15). Meta+V again while it is open closes it.
    void ShowClipboardAt(int x, int y)
    {
        if (isOpen() && m_clipboardOpen) {
            QMetaObject::invokeMethod(m_controller, "dismiss");
            return;
        }
        if (!m_clipboard) {
            return;
        }
        openClipboard(m_clipboard->reelJson(), QPoint(x, y));
    }
    /// Forgets every copy kept (Clear all's action, for other components too).
    void ClearClipboardHistory()
    {
        if (m_clipboard) {
            m_clipboard->clear();
        }
    }

    /// Meta, from the KWin script, with the pointer position KWin had when
    /// Meta was pressed (global compositor coordinates). Meta tapped while the
    /// home pie or the search is open closes it (the maintainer's decision of
    /// 2026-12-07, HS-18).
    void SummonAt(int x, int y)
    {
        if (isOpen()) {
            closeForMeta();
            return;
        }
        summonAt(x, y);
    }

    /// For tick-tock-context-pies: Esc at the top of an app-icon pie that an
    /// app's search row opened (LW-56). The home pie opens where it was, with
    /// the search and its query as they were. False (and nothing opens) when
    /// that pie did not come from the search, or something else opened since.
    bool ReturnToSearch()
    {
        if (!m_searchReturn || m_searchReturn->query.isEmpty()) {
            return false;
        }
        const SearchReturn back = *m_searchReturn;
        m_searchReturn.reset();
        summonAt(back.point.x(), back.point.y());
        QVariant ok;
        QMetaObject::invokeMethod(m_root, "startSearch", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, back.query));
        qInfo("tick-tock-home: back to the search for \"%s\"", qPrintable(back.query));
        return ok.toBool();
    }

    /// Test only, and only when TICKTOCK_HOME_TEST_GRAB is set: saves what
    /// the pie's window shows now as a PNG at `path` (the pictures of the
    /// end-to-end tests, where no screenshot tool is installed).
    bool GrabForTest(const QString &path)
    {
        if (!qEnvironmentVariableIsSet("TICKTOCK_HOME_TEST_GRAB") || !m_window->isVisible()) {
            return false;
        }
        return m_window->grabWindow().save(path, "PNG");
    }

    /// Test only, and only when TICKTOCK_HOME_TEST_CRASH is set: a real fault
    /// (a null write). `kill -SEGV` is not enough: where DrKonqi is missing,
    /// KCrash's handler returns from it and the process lives on.
    void CrashForTest()
    {
        if (qEnvironmentVariableIsSet("TICKTOCK_HOME_TEST_CRASH")) {
            *static_cast<volatile int *>(nullptr) = 1;
        }
    }
    /// SummonAt for a context pie's hub (rule 1.5): the home hub shows
    /// "← targetName" and leads back to that pie (artbook plate hub-home;
    /// maintainer, 2026-12-04). Returns whether the home pie opened.
    bool SummonFromContext(int x, int y, const QString &targetName)
    {
        summonAt(x, y);
        // The engine clears it when the pie closes. An engine without the
        // way back (tick-tock-pie-engine #52) just ignores it.
        m_controller->setProperty("backTarget", targetName);
        return isOpen();
    }

    /// SummonFromContext in the context pie's own place (rule 1.5; motion
    /// study "From a context pie to the home pie", 2026-12-16): the caller's
    /// slices fold into its hub, done in `foldMs`, and its empty disc stays.
    /// This pie opens at once and takes its input, is seen from then on with
    /// its slices unfolding, and has no bloom. The answer comes when it is on
    /// the screen: only then may the caller take its disc away, so there is
    /// never neither of the two. False when no pie opened.
    bool SwapFromContext(int x, int y, const QString &targetName, int foldMs)
    {
        const qint64 folded = QDateTime::currentMSecsSinceEpoch() + qBound(0, foldMs, 1000);
        QMetaObject::invokeMethod(m_root, "appearAt", Q_ARG(QVariant, double(folded)));
        m_controller->setProperty("swapIn", true);
        summonAt(x, y);
        m_controller->setProperty("backTarget", targetName);
        if (!isOpen()) {
            m_controller->setProperty("swapIn", false);
            return false;
        }
        setDelayedReply(true);
        const auto answer = [asked = message(), bus = connection(), told = std::make_shared<bool>(false)] {
            if (!std::exchange(*told, true)) {
                bus.send(asked.createReply(true));
            }
        };
        afterNextFrame([this, folded, answer] {
            // What was swapped is on the screen a frame or two later.
            QTimer::singleShot(int(std::max<qint64>(0, folded - QDateTime::currentMSecsSinceEpoch())) + 50, this, answer);
        });
        QTimer::singleShot(1500, this, answer); // no frame came: closed meanwhile
        return true;
    }

    /// The search overlay at (x, y), global compositor coordinates, with
    /// `text` already typed in, as if typed into the home pie opened there
    /// (rule 2.44): the home pie opens at (x, y) as after Meta and the
    /// overlay takes its place, so Esc or Backspace past the text brings the
    /// pie back (rule 2.49). For tick-tock-context-pies' text-selection pie
    /// (Look up: Search, its #43). Returns whether it opened; empty text is
    /// an error reply.
    bool Search(const QString &text, int x, int y)
    {
        if (text.isEmpty()) {
            sendErrorReply(QDBusError::InvalidArgs, u"no text to search for"_s);
            return false;
        }
        summonAt(x, y);
        QVariant ok;
        QMetaObject::invokeMethod(m_root, "startSearch", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, text));
        if (!ok.toBool()) {
            qWarning("tick-tock-home: Search: the home pie did not open at %d,%d", x, y);
            return false;
        }
        qInfo("tick-tock-home: search at %d,%d for \"%s\"", x, y, qPrintable(text));
        return true;
    }

    /// Whether `app` (a desktop file id; ".desktop" optional) is in the
    /// Favorites ring (rule 1.5). For tick-tock-context-pies' app-icon pie
    /// (Pin: Add to Favorites, a flip slice; context-pies#49).
    bool IsFavorite(const QString &app)
    {
        return favoriteApps().contains(desktopId(app));
    }

    /// Adds `app` at the end of the Favorites ring (`on`), or removes it,
    /// where the ring's apps come from (favorites()): Plasma's launcher
    /// favorites, so Kickoff and the ring stay one list, or ticktockrc
    /// [Home] FavoriteApps once the person has set Tick-Tock's own. Editing
    /// the placeholder ring stores what it showed, edited, as Plasma's
    /// favorites. Without kactivitymanagerd it goes to ticktockrc. Returns
    /// whether it is a favorite now. An empty id, or adding an app that is
    /// not installed, is an error reply (InvalidArgs). FavoritesChanged
    /// follows any change.
    bool SetFavorite(const QString &app, bool on)
    {
        const QString id = desktopId(app);
        if (id.isEmpty()) {
            sendErrorReply(QDBusError::InvalidArgs, u"no app id"_s);
            return false;
        }
        const Favorites now = favorites();
        if (on == now.apps.contains(id)) {
            return on;
        }
        if (on && !KService::serviceByStorageId(id)) {
            sendErrorReply(QDBusError::InvalidArgs, u"no app \"%1\""_s.arg(id));
            return false;
        }
        QStringList apps = now.apps;
        if (on) {
            apps.append(id);
        } else {
            apps.removeAll(id);
        }
        const char *where = "ticktockrc";
        if (now.source != Favorites::TickTock && plasmaFavoritesReadable() && setPlasmaFavorite(now, id, on, apps)) {
            where = "Plasma's favorites";
        } else {
            HomeSettings *settings = HomeSettings::self();
            settings->setFavoriteApps(apps);
            settings->save();
        }
        qInfo("tick-tock-home: %s %s Favorites (%s)", qPrintable(id), on ? "added to" : "removed from", where);
        m_favoritesNoted = apps;
        Q_EMIT FavoritesChanged(apps);
        return on;
    }

    /// The home pie opened from another component's widget, such as The
    /// Timepiece's clock (rules 4.2, 4.13 to 4.15): the engine's anchored,
    /// hubless fan with its apex at (x, y), in global compositor coordinates,
    /// opening toward `anchor`: top, bottom, left or right (a half circle),
    /// or top-left, top-right, bottom-left or bottom-right (a quarter fan).
    /// `screen` is the output's name (QScreen::name, as KWin names it), or
    /// empty for the one under the point. Whatever is chosen runs here, as
    /// after Meta. An unknown anchor or screen is an error reply and opens
    /// nothing. It opens at the home pie's remembered zoom ("home").
    void SummonAnchored(int x, int y, const QString &anchor, const QString &screen)
    {
        summonAnchored(x, y, anchor, screen, u"home"_s);
    }

    /// As SummonAnchored, for a fan that is its own element with its own
    /// remembered zoom (tick-tock-pie-engine docs/zoom.md): `zoomKey` names
    /// it, such as "timepiece/home" for the home fan opened from The
    /// Timepiece. Empty: "home", as SummonAnchored.
    void SummonAnchoredKeyed(int x, int y, const QString &anchor, const QString &screen, const QString &zoomKey)
    {
        summonAnchored(x, y, anchor, screen, zoomKey.isEmpty() ? u"home"_s : zoomKey);
    }

    /// The home menu as this app would open it now (installed apps,
    /// favorites, which power actions the session allows), as an
    /// org.ticktock.menu document (tick-tock-pie-engine, docs/menu-model.md).
    /// For a component that draws the home fan itself because a stroke
    /// cannot leave its own surface (The Timepiece's clock, rule 4.2); it
    /// hands the chosen path back to Activate. Music is a plain action there
    /// (menuForOthers), not the music control.
    QString Menu()
    {
        return m_documentForOthers.of(menuForOthers(currentHomeMenu(), musicNow()));
    }

    /// Menu() for a component that can do more than run leaves: it shows the
    /// music control (tick-tock-controls' ControlHost with a mediaSource),
    /// leaves its pie open after an action that stays until ActivateStaying
    /// answers, and puts what MenuItemChanged says in its open pie (the
    /// engine's setItem). Then Music is there as in this app's own pie.
    QString HostMenu()
    {
        m_hosts = true;
        m_musicShown = musicState();
        return m_document.of(currentHomeMenu());
    }

    /// Activate for HostMenu's leaves. The answer comes when the action has
    /// run: empty when it worked, else why not, in words for the hub. At once
    /// for an action that does not stay. No such choice: an error reply.
    QString ActivateStaying(const QString &path)
    {
        const ticktock::pieengine::Menu menu = currentHomeMenu();
        std::vector<std::string> ids;
        for (const QString &id : path.split(u'/', Qt::SkipEmptyParts)) {
            ids.push_back(id.toStdString());
        }
        const ticktock::pieengine::MenuItem *leaf = choosableLeaf(menu, ids);
        if (!leaf) {
            sendErrorReply(QDBusError::InvalidArgs, u"no such choice \"%1\""_s.arg(path));
            return {};
        }
        const QStringList at = path.split(u'/', Qt::SkipEmptyParts);
        if (leaf->action.type == actions::OpenMusicApp) {
            noteAction(at, QString::fromStdString(leaf->action.type), {});
            setDelayedReply(true);
            openMusicApp([asked = message(), bus = connection()](const QString &error) {
                bus.send(asked.createReply(error));
            });
            return {};
        }
        QVariantMap args;
        for (const auto &[key, value] : leaf->action.args) {
            args.insert(QString::fromStdString(key), QString::fromStdString(value));
        }
        run(at, QString::fromStdString(leaf->action.type), args);
        return {};
    }

    /// Runs the leaf at `path` exactly as choosing it in the home pie would:
    /// the ids from the root down, separated by "/" ("table", "power/lock",
    /// "favorites/app:org.kde.konsole"; "home/" may lead). The menu is built
    /// again for the call. False, and nothing runs, for an unknown path, a
    /// dimmed item or a submenu.
    bool Activate(const QString &path)
    {
        const ticktock::pieengine::Menu menu = menuForOthers(currentHomeMenu(), musicNow());
        std::vector<std::string> ids;
        for (const QString &id : path.split(u'/', Qt::SkipEmptyParts)) {
            ids.push_back(id.toStdString());
        }
        const ticktock::pieengine::MenuItem *leaf = choosableLeaf(menu, ids);
        if (!leaf) {
            qInfo("tick-tock-home: Activate(%s): no such choice", qPrintable(path));
            return false;
        }
        QVariantMap args;
        for (const auto &[key, value] : leaf->action.args) {
            args.insert(QString::fromStdString(key), QString::fromStdString(value));
        }
        run(path.split(u'/', Qt::SkipEmptyParts), QString::fromStdString(leaf->action.type), args);
        return true;
    }

    /// Test hook: the direction of the slice named `label` in the newest
    /// level, in degrees clockwise from 12 o'clock, or -1.
    double SliceDirection(const QString &label)
    {
        const QVariantList levels = m_controller->property("levels").toList();
        if (levels.isEmpty()) {
            return -1;
        }
        for (const QVariant &v : levels.last().toMap().value(u"slices"_s).toList()) {
            const QVariantMap slice = v.toMap();
            if (slice.value(u"label"_s).toString() == label) {
                return slice.value(u"center"_s).toDouble();
            }
        }
        return -1;
    }

    /// Test hook: where `letter` is on the open reel's ring of letters,
    /// global compositor coordinates ("x y"); empty with no reel up or no
    /// such letter, "none" when the controls have no slide that keeps the
    /// pointer (ownsPointer).
    QString ReelLetter(const QString &letter)
    {
        QObject *controls = m_root->property("controls").value<QObject *>();
        if (!controls || controls->metaObject()->indexOfProperty("ownsPointer") < 0) {
            return u"none"_s;
        }
        QObject *reel = controls->property("reel").value<QObject *>();
        const QRect screen = m_window->screen() ? m_window->screen()->geometry() : QRect();
        for (const QVariant &v : reel ? reel->property("letters").toList() : QVariantList()) {
            const QVariantMap l = v.toMap();
            if (l.value(u"letter"_s).toString() == letter) {
                return u"%1 %2"_s.arg(screen.x() + qRound(l.value(u"x"_s).toDouble())).arg(screen.y() + qRound(l.value(u"y"_s).toDouble()));
            }
        }
        return QString();
    }

    /// Test hook: a point in the middle of the newest level's slice `label`,
    /// halfway between its inner edge and its rim, in global compositor
    /// coordinates ("x y"); empty when there is no such slice. For taps.
    QString SlicePoint(const QString &label)
    {
        const QVariantList levels = m_controller->property("levels").toList();
        if (levels.isEmpty()) {
            return {};
        }
        const QVariantMap level = levels.last().toMap();
        const QRect screen = m_window->screen() ? m_window->screen()->geometry() : QRect();
        for (const QVariant &v : level.value(u"slices"_s).toList()) {
            const QVariantMap slice = v.toMap();
            if (slice.value(u"label"_s).toString() != label) {
                continue;
            }
            const double inner = std::max(level.value(u"innerRadius"_s).toDouble(), level.value(u"hubRadius"_s).toDouble());
            const double r = (inner + level.value(u"radius"_s).toDouble()) / 2;
            const double a = qDegreesToRadians(slice.value(u"center"_s).toDouble());
            return u"%1 %2"_s.arg(qRound(screen.x() + level.value(u"x"_s).toDouble() + r * std::sin(a)))
                .arg(qRound(screen.y() + level.value(u"y"_s).toDouble() - r * std::cos(a)));
        }
        return {};
    }

    /// Test hook: the middle of the parent's node, where it is drawn and
    /// pressed ("x y", global). It makes room for a submenu opened inside its
    /// pie, so it is not always where the pie was; empty without a parent.
    QString NodePoint()
    {
        const QVariantList levels = m_controller->property("levels").toList();
        if (levels.size() < 2) {
            return {};
        }
        const QVariantMap parent = levels.at(levels.size() - 2).toMap();
        const QRect screen = m_window->screen() ? m_window->screen()->geometry() : QRect();
        return u"%1 %2"_s.arg(screen.x() + qRound(parent.value(u"x"_s).toDouble())).arg(screen.y() + qRound(parent.value(u"y"_s).toDouble()));
    }

    /// Test hook: the slice labels of the newest level, in order, one per line,
    /// with "(dimmed)" after a dimmed one.
    QString SliceLabels()
    {
        QStringList out;
        const QVariantList levels = m_controller->property("levels").toList();
        if (!levels.isEmpty()) {
            for (const QVariant &v : levels.last().toMap().value(u"slices"_s).toList()) {
                const QVariantMap slice = v.toMap();
                out << slice.value(u"label"_s).toString() + (slice.value(u"enabled"_s).toBool() ? QString() : u" (dimmed)"_s);
            }
        }
        return out.join(u'\n');
    }

    /// Test hook: the home menu document as it would be summoned now.
    QString HomeMenu()
    {
        return QString::fromStdString(ticktock::pieengine::writeMenu(currentHomeMenu()));
    }

private:
    /// Opens a clipboard menu (the reel, or an entry's pie) at `at`, global
    /// compositor coordinates; one that is open goes first.
    void openClipboard(const QString &json, QPoint at)
    {
        m_searchReturn.reset();
        if (isOpen()) {
            QMetaObject::invokeMethod(m_controller, "dismiss");
        }
        endWarmUp("the clipboard");
        moveTo(QGuiApplication::screenAt(at));
        showWindow();
        m_window->requestActivate();
        const QRect screen = m_window->screen() ? m_window->screen()->geometry() : QRect();
        m_clipboardPoint = at;
        m_lastSummon = u"%1,%2"_s.arg(at.x() - screen.x()).arg(at.y() - screen.y());
        QVariant ok;
        QMetaObject::invokeMethod(m_root, "summonClipboard", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, json), Q_ARG(QVariant, qreal(at.x() - screen.x())),
                                  Q_ARG(QVariant, qreal(at.y() - screen.y())));
        m_clipboardOpen = ok.toBool();
        if (!m_clipboardOpen) {
            qWarning("tick-tock-home: the clipboard reel did not open: %s", qPrintable(m_controller->property("lastError").toString()));
        }
    }

    void runClipboard(const QString &type, quint64 id)
    {
        using namespace ticktock::homesearch;
        if (!m_clipboard) {
            return;
        }
        if (type == QLatin1String(clipboardactions::Paste) || type == QLatin1String(clipboardactions::PastePlain)) {
            if (m_clipboard->offer(id, type == QLatin1String(clipboardactions::PastePlain))) {
                m_pasteAfterClose = m_clipboard->pasteOnPick();
            }
        } else if (type == QLatin1String(clipboardactions::Remove)) {
            m_clipboard->remove(id);
            // Back to the reel, where it was (or the empty hub).
            QTimer::singleShot(0, this, [this] {
                openClipboard(m_clipboard->reelJson(), m_clipboardPoint);
            });
        } else if (type == QLatin1String(clipboardactions::ClearAll)) {
            m_clipboard->clear();
        }
    }

    QString clipboardState() const
    {
        if (!m_clipboard) {
            return u"none"_s;
        }
        return u"kept=%1 secrets=%2 files=%3 open=%4"_s.arg(m_clipboard->history().size())
            .arg(m_clipboard->skippedSecrets())
            .arg(m_clipboard->skippedFiles())
            .arg(isOpen() && m_clipboardOpen ? 1 : 0);
    }

    /// Opens the home pie at (x, y), global compositor coordinates; one that
    /// is open goes first.
    void summonAt(int x, int y)
    {
        m_clipboardOpen = false;
        m_searchReturn.reset();
        if (isOpen()) {
            QMetaObject::invokeMethod(m_controller, "dismiss");
        }
        endWarmUp("a summon");
        m_clock.start();
        moveTo(QGuiApplication::screenAt(QPoint(x, y)));
        showWindow();
        m_window->requestActivate();
        const QRect screen = m_window->screen() ? m_window->screen()->geometry() : QRect();
        const qreal lx = x - screen.x();
        const qreal ly = y - screen.y();
        m_lastSummon = u"%1,%2"_s.arg(qRound(lx)).arg(qRound(ly));
        m_homePoint = QPoint(x, y);
        // Through the input layer, so the keyboard row's Meta binding decides
        // the pie mode (tick-tock-input, docs/matrix-data.md).
        QMetaObject::invokeMethod(m_input, "modifierTapped", Q_ARG(QString, u"Meta"_s), Q_ARG(qreal, lx), Q_ARG(qreal, ly));
    }

    /// Meta tapped while the home pie or its search is open (HS-18): it
    /// closes, the search with it, as Esc does twice.
    void closeForMeta()
    {
        qInfo("tick-tock-home: Meta while open: closed");
        if (searchActive()) {
            QMetaObject::invokeMethod(m_search, "reset");
        }
        QMetaObject::invokeMethod(m_controller, "dismiss");
    }

    // The escape hatch (maintainer, 2026-12-04; plan 7.2): choosing Table also
    // restarts The Timepiece, through systemd so that a hung one goes too, but
    // only one that does not answer (LW-04): a restarted Timepiece maps its
    // window, and KWin then leaves the desktop it was just asked to show.
    // When it is restarted, the desktop is shown again once it is back.
    // Without the unit (a nested session, a start without systemd) nothing
    // happens.
    void restartTimepieceIfHung()
    {
        const QString service = u"org.ticktock.Timepiece"_s;
        // A property, answered on The Timepiece's own thread: a hung one
        // does not answer it (D-Bus's own Ping would still be answered).
        QDBusMessage get = QDBusMessage::createMethodCall(service, u"/Timepiece"_s, u"org.freedesktop.DBus.Properties"_s, u"Get"_s);
        get << service << u"Presence"_s;
        auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(get, 2000), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, service](QDBusPendingCallWatcher *w) {
            w->deleteLater();
            if (!w->isError()) {
                qInfo("tick-tock-home: The Timepiece answers: not restarted");
                return;
            }
            qInfo("tick-tock-home: The Timepiece does not answer (%s)", qPrintable(w->error().message()));
            // Shown again once it is back on the bus and has had time to map
            // its window (KWin leaves the desktop then); given up after 15 s.
            auto *back = new QDBusServiceWatcher(service, QDBusConnection::sessionBus(), QDBusServiceWatcher::WatchForRegistration, this);
            connect(back, &QDBusServiceWatcher::serviceRegistered, this, [this, back] {
                back->deleteLater();
                QTimer::singleShot(1000, this, [this] {
                    qInfo("tick-tock-home: The Timepiece is back: the Table again");
                    showDesktop();
                });
            });
            QTimer::singleShot(15000, back, &QObject::deleteLater);
            restartTimepiece();
        });
    }
    /// Context over what gives no context pie: the pie a right-click at
    /// `at` (global logical coordinates) gives on the Table, from
    /// tick-tock-table in plasmashell (table#124): the Table pie on bare
    /// wallpaper, a widget's pie on a widget. False when no Table is there,
    /// a window covers the point or the overlay is up; then nothing opens,
    /// as before, and the log says so.
    void showTablePieAt(QPoint at)
    {
        QDBusMessage call = QDBusMessage::createMethodCall(u"org.kde.plasmashell"_s, u"/org/ticktock/Table"_s, u"org.ticktock.Table"_s, u"ShowTablePieAt"_s);
        call << at.x() << at.y();
        qInfo("tick-tock-home: Context: asking the Table for its pie at %d,%d (global logical)", at.x(), at.y());
        auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call, 3000), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [at](QDBusPendingCallWatcher *w) {
            const QDBusPendingReply<bool> reply = *w;
            if (reply.isError() || !reply.value()) {
                qInfo("tick-tock-home: Context: no Table pie at %d,%d either%s; nothing opens", at.x(), at.y(),
                      reply.isError() ? qPrintable(u" ("_s + reply.error().message() + u')') : "");
            } else {
                qInfo("tick-tock-home: Context: the Table's pie at %d,%d", at.x(), at.y());
            }
            w->deleteLater();
        });
    }
    void showDesktop()
    {
        QDBusMessage call = QDBusMessage::createMethodCall(u"org.kde.KWin"_s, u"/KWin"_s, u"org.kde.KWin"_s, u"showDesktop"_s);
        call << true;
        QDBusConnection::sessionBus().asyncCall(call);
    }
    void restartTimepiece()
    {
        const QString unit = u"app-org.ticktock.Timepiece@autostart.service"_s;
        QDBusMessage call = QDBusMessage::createMethodCall(u"org.freedesktop.systemd1"_s, u"/org/freedesktop/systemd1"_s,
                                                           u"org.freedesktop.systemd1.Manager"_s, u"RestartUnit"_s);
        call << unit << u"replace"_s;
        auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [unit](QDBusPendingCallWatcher *w) {
            if (w->isError()) {
                qInfo("tick-tock-home: %s not restarted: %s", qPrintable(unit), qPrintable(w->error().message()));
            } else {
                qInfo("tick-tock-home: restarting %s", qPrintable(unit));
            }
            w->deleteLater();
        });
    }

private Q_SLOTS:
    /// A control (the A to Z reel, a dial) or the search opened in the pie's
    /// place: times its opening, from the release or the key that chose it,
    /// for noteOpened().
    void onOpeningChanged()
    {
        QObject *controls = m_root->property("controls").value<QObject *>();
        const QString type = searchActive() ? u"search"_s : controls ? controls->property("activeType").toString() : QString();
        if (type == m_openedType) {
            return;
        }
        m_openedType = type;
        if (type.isEmpty() || !m_chosen.isValid()) {
            return;
        }
        {
            const QMutexLocker lock(&m_framesMutex);
            m_frames.clear();
        }
        m_openedAfter = m_chosen.elapsed();
        disconnect(m_frameWatch);
        // The first frame that has the control in it, and each one after.
        connect(m_window, &QQuickWindow::beforeSynchronizing, this, [this, clock = m_chosen] {
            m_frameWatch = connect(m_window, &QQuickWindow::frameSwapped, this, [this, clock] {
                const QMutexLocker lock(&m_framesMutex);
                m_frames.append(clock.nsecsElapsed() / 1000);
            }, Qt::DirectConnection);
        }, Qt::ConnectionType(Qt::DirectConnection | Qt::SingleShotConnection));
        m_openingDone.start(1500);
    }

    /// kactivitymanagerd linked or unlinked a resource: for the favorites
    /// agent, FavoritesChanged when the ring's apps changed.
    void onFavoriteLinked(const QString &agent, const QString &resource, const QString &activity)
    {
        Q_UNUSED(resource)
        Q_UNUSED(activity)
        if (agent != plasmaFavoritesAgent()) {
            return;
        }
        const QStringList apps = favoriteApps();
        if (apps != m_favoritesNoted) {
            m_favoritesNoted = apps;
            qInfo("tick-tock-home: Plasma's favorites changed: %lld in the Favorites ring", qlonglong(apps.size()));
            Q_EMIT FavoritesChanged(apps);
        }
    }

    void onSummonRequested(const QString &kind, qreal x, qreal y, bool held, int mode)
    {
        if (kind != "home"_L1) {
            return; // context pies come with tick-tock-context-pies
        }
        const qint64 shown = m_clock.isValid() ? m_clock.elapsed() : -1;
        const QString json = m_document.of(currentHomeMenu());
        m_musicShown = musicState();
        const qint64 menuRead = m_clock.isValid() ? m_clock.elapsed() : -1;
        QVariant ok;
        QMetaObject::invokeMethod(m_root, "summonHome", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, json), Q_ARG(QVariant, x), Q_ARG(QVariant, y),
                                  Q_ARG(QVariant, mode), Q_ARG(QVariant, held));
        if (!ok.toBool()) {
            qWarning("tick-tock-home: the home menu was refused: %s", qPrintable(m_controller->property("lastError").toString()));
            m_window->hide();
            return;
        }
        // x, y are on the pie's output; the global point is the summon's.
        qInfo("tick-tock-home: home pie at %d,%d, %lld ms after Meta, on %s (device pixel ratio %s; global %d,%d)", qRound(x), qRound(y),
              m_clock.isValid() ? m_clock.elapsed() : -1, qPrintable(screenName()), qPrintable(QString::number(m_window->devicePixelRatio())),
              m_homePoint.x(), m_homePoint.y());
        if (m_clock.isValid()) {
            noteFirstFrame(shown, menuRead - shown, m_clock.elapsed() - menuRead);
        }
    }

    void run(const QStringList &path, const QString &type, const QVariantMap &args)
    {
        noteAction(path, type, args); // a clipboard action's args are the entry's number only
        if (type.startsWith(u"clipboard."_s)) {
            runClipboard(type, args.value(u"entry"_s).toULongLong());
            return;
        }

        if (type == QLatin1String(actions::LaunchApp)) {
            const KService::Ptr service = KService::serviceByStorageId(args.value(u"app"_s).toString());
            if (!service) {
                qWarning("tick-tock-home: no app %s", qPrintable(args.value(u"app"_s).toString()));
                return;
            }
            // One of its desktop actions (Capture's Region, Window…), when asked.
            const QString actionName = args.value(u"action"_s).toString();
            if (!actionName.isEmpty()) {
                const QList<KServiceAction> serviceActions = service->actions();
                const auto it = std::find_if(serviceActions.cbegin(), serviceActions.cend(), [&](const KServiceAction &a) {
                    return a.name() == actionName;
                });
                if (it == serviceActions.cend()) {
                    qWarning("tick-tock-home: %s has no action %s", qPrintable(service->storageId()), qPrintable(actionName));
                    return;
                }
                auto *job = new KIO::ApplicationLauncherJob(*it);
                job->start();
                return;
            }
            auto *job = new KIO::ApplicationLauncherJob(service);
            job->start();
        } else if (type == QLatin1String(actions::OpenMusicApp)) {
            // Only the pie that is still waiting for it: the person may have
            // closed that one, and opened another. (Any other way in has none.)
            openMusicApp([this, path](const QString &error) {
                if (isOpen() && m_controller->property("pendingPath").toStringList() == path) {
                    QMetaObject::invokeMethod(m_controller, "done", Q_ARG(QString, error));
                }
            });
        } else if (type == QLatin1String(actions::OpenMusicPlayer)) {
            if (m_dryRun || !m_media) {
                qInfo("tick-tock-home: the player's window not asked for");
                return;
            }
            QMetaObject::invokeMethod(m_media, "openPlayer");
        } else if (type == QLatin1String(actions::OpenSettings) || type == QLatin1String(actions::OpenInputSettings)) {
            QString module = args.value(u"module"_s).toString();
            if (type == QLatin1String(actions::OpenInputSettings)) {
                // The page for the input in use (artbook 5.13, rule 1.5): the
                // input layer's active input when it was chosen.
                const QString input = m_input->property("activeInput").toString();
                module = QString::fromStdString(inputSettingsModule(input.toStdString(), environment().settingsModules));
                m_lastAction += u" input="_s + input + u" module="_s + module;
                qInfo("tick-tock-home: Input settings for %s: %s", qPrintable(input), qPrintable(module));
            }
            if (m_dryRun) {
                qInfo("tick-tock-home: TICKTOCK_HOME_DRY_RUN: System Settings %s not opened", qPrintable(module));
                return;
            }
            auto *job = new KIO::CommandLauncherJob(u"systemsettings"_s, module.isEmpty() ? QStringList() : QStringList{module});
            job->setDesktopName(u"systemsettings"_s);
            job->start();
        } else if (type == QLatin1String(actions::OpenFolder)) {
            const QUrl url(args.value(u"url"_s).toString());
            if (m_dryRun) {
                qInfo("tick-tock-home: TICKTOCK_HOME_DRY_RUN: %s not opened", qPrintable(url.toString()));
                return;
            }
            auto *job = new KIO::OpenUrlJob(url);
            job->start();
        } else if (type == QLatin1String(actions::ShowWindowOverview)) {
            // tick-tock-windows, docs/dbus-api.md: every way in opens the same
            // overview (rule 5.15); the source only reaches its reports.
            QDBusMessage call = QDBusMessage::createMethodCall(u"org.ticktock.Windows"_s, u"/Windows"_s, u"org.ticktock.Windows"_s, u"ShowOverview"_s);
            call << u"home"_s;
            QDBusConnection::sessionBus().asyncCall(call);
        } else if (type == QLatin1String(actions::ShowContext)) {
            // tick-tock-context-pies' ShowContextAt (agreed 2026-12-01): the
            // context pie of what is at the home pie's spot, opened there; for
            // the keyboard, of the focused item. Its reply comes late (up to
            // about 1.5 s), so it is not waited for. Interpretation: with
            // nothing there that gives a menu, nothing opens.
            const QString input = m_input->property("activeInput").toString();
            m_lastAction += u" at=%1,%2 input=%3"_s.arg(m_homePoint.x()).arg(m_homePoint.y()).arg(input);
            // Home and context swap in place (motion studies; audit F-04):
            // the home pie closes with the Swap reason, folding its slices
            // into the hub while the context pie opens over it. The context
            // pies' lookup skips Tick-Tock's own windows (LW-02), so the
            // surface may stay up through the fold. With an engine that has
            // no swapOut, the window goes first, as before.
            if (m_controller->metaObject()->indexOfMethod("swapOut()") >= 0) {
                QMetaObject::invokeMethod(m_controller, "swapOut");
            } else {
                m_window->hide();
                QGuiApplication::sync();
            }
            QDBusMessage call = QDBusMessage::createMethodCall(u"org.ticktock.ContextPies"_s, u"/ContextPies"_s, u"org.ticktock.ContextPies"_s,
                                                               u"ShowContextAt"_s);
            call << m_homePoint.x() << m_homePoint.y() << input;
            qInfo("tick-tock-home: Context: asking for the context pie at %d,%d (global logical, %s)", m_homePoint.x(), m_homePoint.y(),
                  qPrintable(screenName()));
            auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call, 3000), this);
            const QPoint at = m_homePoint;
            connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, at](QDBusPendingCallWatcher *w) {
                const QDBusPendingReply<bool> reply = *w;
                if (reply.isError() || !reply.value()) {
                    qInfo("tick-tock-home: Context: no context pie there%s", reply.isError() ? qPrintable(u" ("_s + reply.error().message() + u')') : "");
                    showTablePieAt(at);
                }
                w->deleteLater();
            });
        } else if (type == QLatin1String(actions::ShowTable)) {
            // Interpretation: until tick-tock-table exists, the Table is
            // Plasma's desktop, and KWin shows it.
            showDesktop();
            restartTimepieceIfHung(); // after, so it happens behind the Table
        } else if (type.startsWith("power."_L1)) {
            if (m_dryRun) {
                qInfo("tick-tock-home: TICKTOCK_HOME_DRY_RUN: %s not run", qPrintable(type));
                return;
            }
            if (type == QLatin1String(actions::Lock)) {
                m_session.lock();
            } else if (type == QLatin1String(actions::Logout)) {
                m_session.requestLogout(); // asks first when the person's settings say so
            } else if (type == QLatin1String(actions::Sleep)) {
                m_session.suspend();
            } else if (type == QLatin1String(actions::Hibernate)) {
                m_session.hibernate();
            } else if (type == QLatin1String(actions::Restart)) {
                m_session.requestReboot();
            } else if (type == QLatin1String(actions::Shutdown)) {
                m_session.requestShutdown();
            }
        } else {
            qWarning("tick-tock-home: unknown action %s", qPrintable(type));
        }
    }

    /// A media player opened or went, or the default music app is another: the
    /// open pie's Music slice changes in its place (the engine's setItem), and
    /// with it what the search finds. Nothing else of the pie moves. Other
    /// hosts of the fan are told too.
    void updateMusic()
    {
        const QString state = musicState();
        if (state == m_musicShown) {
            return;
        }
        m_musicShown = state;
        if (!isOpen() && !m_hosts) {
            return; // the next summon builds its own menu
        }
        const QByteArray json = m_document.of(currentHomeMenu()).toUtf8();
        m_root->setProperty("homeMenu", QString::fromUtf8(json));
        const QJsonArray items = QJsonDocument::fromJson(json).object().value("menu"_L1).toObject().value("items"_L1).toArray();
        for (const QJsonValue &item : items) {
            if (item["id"_L1].toString() == "music"_L1) {
                const QString slice = QString::fromUtf8(QJsonDocument(item.toObject()).toJson(QJsonDocument::Compact));
                if (m_hosts) {
                    Q_EMIT MenuItemChanged(u"music"_s, slice);
                }
                if (!isOpen()) {
                    break;
                }
                bool set = false;
                QMetaObject::invokeMethod(m_controller, "setItem", Q_RETURN_ARG(bool, set), Q_ARG(QStringList, QStringList{u"music"_s}),
                                          Q_ARG(QString, slice));
                qInfo("tick-tock-home: Music under the open pie: %s%s", qPrintable(state), set ? "" : " (not taken)");
            }
        }
    }

    void onSearchRan(const QString &group, const QString &text)
    {
        m_lastAction = u"search "_s + group + u": "_s + text;
        qInfo("tick-tock-home: %s", qPrintable(m_lastAction));
    }

    /// An app's app-icon pie (tick-tock-context-pies' ShowAppActions, its
    /// #49) at (x, y) on this window's screen. The context pie opening
    /// closes this one (one pie at a time). Not waited for.
    /// An app's row in the search asked for its app-icon pie: what was
    /// searched is kept, so that Esc at the top of that pie can come back
    /// to it (ReturnToSearch, LW-56).
    void showAppActionsFromSearch(const QString &app, qreal x, qreal y)
    {
        m_searchReturn = SearchReturn{m_search->property("query").toString(), m_homePoint};
        showAppActions(app, x, y);
    }

    void showAppActions(const QString &app, qreal x, qreal y)
    {
        const QRect screen = m_window->screen() ? m_window->screen()->geometry() : QRect();
        const int gx = screen.x() + qRound(x);
        const int gy = screen.y() + qRound(y);
        m_lastAction = u"app.actions app=%1 at=%2,%3"_s.arg(app).arg(gx).arg(gy);
        qInfo("tick-tock-home: %s", qPrintable(m_lastAction));
        QDBusMessage call = QDBusMessage::createMethodCall(u"org.ticktock.ContextPies"_s, u"/ContextPies"_s, u"org.ticktock.ContextPies"_s,
                                                           u"ShowAppActions"_s);
        call << app << gx << gy;
        QDBusConnection::sessionBus().asyncCall(call);
    }

    /// The home hub's way back: context pies reopens its last pie at the
    /// home pie's centre. Its opening closes this pie (one pie at a time).
    void reopenContext(qreal x, qreal y)
    {
        const QRect screen = m_window->screen() ? m_window->screen()->geometry() : QRect();
        QDBusMessage call = QDBusMessage::createMethodCall(u"org.ticktock.ContextPies"_s, u"/ContextPies"_s, u"org.ticktock.ContextPies"_s,
                                                           u"ReopenLast"_s);
        call << screen.x() + qRound(x) << screen.y() + qRound(y);
        auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call, 3000), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
            const QDBusPendingReply<bool> reply = *w;
            if (reply.isError() || !reply.value()) {
                // Its target is gone: home stays, without a way back.
                m_controller->setProperty("backTarget", QString());
            }
            w->deleteLater();
        });
    }

    void onAnswerCopied(const QString &text)
    {
        m_lastAction = u"search copied: "_s + text;
        qInfo("tick-tock-home: %s", qPrintable(m_lastAction));
    }

    // After every close, also another pie taking over (tick-tock-pie-engine
    // docs/one-pie.md: closed(Dismissed), nothing run), once the look's close
    // motion has played (docs/looks.md, "Closing"; a summon before then
    // cancels it): the surface goes, and with it the exclusive keyboard. The
    // pie's open going false at the close itself unblocks the global shortcuts
    // (shortcutowner.h) and resets the search (Home.qml). It never reopens on
    // its own.
    void onCloseFinished()
    {
        m_window->hide();
        m_prepare.start(); // what was chosen is in Recent by then
        if (m_pasteAfterClose) {
            m_pasteAfterClose = false;
            // Once the window that had the keyboard has it back. PLACEHOLDER delay.
            QTimer::singleShot(120, this, [this] {
                if (m_clipboard && m_clipboard->sendKeys && !m_clipboard->sendKeys()) {
                    qInfo("tick-tock-home: clipboard: no fake input from the compositor; the copy is on the clipboard to paste");
                }
            });
        }
    }

    /// The clipboard reel's More orbit: the marked entry's own pie at the
    /// orbit (`x`, `y` on the pie's window).
    void showClipboardEntry(int menuIndex, qreal x, qreal y)
    {
        if (!m_clipboard || menuIndex < 0 || std::size_t(menuIndex) >= m_clipboard->history().size()) {
            return;
        }
        const quint64 id = m_clipboard->history().entries()[std::size_t(menuIndex)].id;
        const QRect screen = m_window->screen() ? m_window->screen()->geometry() : QRect();
        openClipboard(m_clipboard->entryPieJson(id), QPoint(screen.x() + qRound(x), screen.y() + qRound(y)));
    }

private:
    /// SummonAnchored and SummonAnchoredKeyed (D-Bus slots above).
    void summonAnchored(int x, int y, const QString &anchor, const QString &screen, const QString &zoomKey)
    {
        m_clipboardOpen = false;
        const std::optional<ticktock::pieengine::Anchor> fan = fanToward(anchor.toStdString());
        if (!fan) {
            sendErrorReply(QDBusError::InvalidArgs, u"unknown anchor \"%1\" (top, bottom, left, right, top-left, top-right, bottom-left, bottom-right)"_s.arg(anchor));
            return;
        }
        QScreen *target = nullptr;
        if (screen.isEmpty()) {
            target = QGuiApplication::screenAt(QPoint(x, y));
        } else {
            for (QScreen *s : QGuiApplication::screens()) {
                if (s->name() == screen) {
                    target = s;
                }
            }
            if (!target) {
                sendErrorReply(QDBusError::InvalidArgs, u"no screen \"%1\""_s.arg(screen));
                return;
            }
        }
        if (isOpen()) {
            QMetaObject::invokeMethod(m_controller, "dismiss");
        }
        endWarmUp("a summon");
        m_clock.start();
        moveTo(target);
        showWindow();
        m_window->requestActivate();
        const QRect geometry = m_window->screen() ? m_window->screen()->geometry() : QRect();
        const qreal lx = x - geometry.x();
        const qreal ly = y - geometry.y();
        m_lastSummon = u"%1,%2 %3"_s.arg(qRound(lx)).arg(qRound(ly)).arg(anchor);
        m_homePoint = QPoint(x, y);

        const QString json = m_document.of(currentHomeMenu());
        m_musicShown = musicState();
        QVariant ok;
        QMetaObject::invokeMethod(m_root, "summonHomeFan", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, json), Q_ARG(QVariant, lx), Q_ARG(QVariant, ly),
                                  Q_ARG(QVariant, int(fan->form)), Q_ARG(QVariant, fan->spanStart), Q_ARG(QVariant, fan->deadRadius),
                                  Q_ARG(QVariant, zoomKey));
        if (!ok.toBool()) {
            qWarning("tick-tock-home: the home menu was refused: %s", qPrintable(m_controller->property("lastError").toString()));
            m_window->hide();
            return;
        }
        qInfo("tick-tock-home: home fan toward %s at %d,%d (zoom key %s)", qPrintable(anchor), qRound(lx), qRound(ly), qPrintable(zoomKey));
    }

    /// A desktop file id without ".desktop".
    static QString desktopId(QString app)
    {
        if (app.endsWith(u".desktop"_s)) {
            app.chop(8);
        }
        return app;
    }

    /// The Favorites ring's apps and where they come from.
    struct Favorites {
        enum Source { TickTock, Plasma, Placeholder };
        QStringList apps; ///< Desktop ids, in the ring's order.
        Source source = Placeholder;
        QStringList resources; ///< Plasma's favorites as stored, in order (Plasma).
        QString client; ///< The launcher whose saved order was used (Plasma).
        QString activity; ///< kactivitymanagerd's current activity.
    };

    /// The Favorites ring's apps, read live: ticktockrc [Home] FavoriteApps
    /// once the person has set it (homesettings.kcfg); otherwise Plasma's
    /// launcher favorites, in the launcher's order (plasmafavorites.h);
    /// with none of those installed, the placeholder list's installed apps.
    Favorites favorites() const
    {
        Favorites out;
        HomeSettings *settings = HomeSettings::self();
        settings->load();
        if (!settings->findItem(u"FavoriteApps"_s)->isDefault()) {
            out.source = Favorites::TickTock;
            out.apps = settings->favoriteApps();
            return out;
        }
        if (plasmaFavoritesReadable()) {
            out.activity = currentActivity();
            const QStringList linked = linkedFavoriteResources(out.activity);
            if (!linked.isEmpty()) {
                const KSharedConfigPtr statsrc = KSharedConfig::openConfig(u"kactivitymanagerd-statsrc"_s);
                statsrc->reparseConfiguration();
                out.resources = orderFavorites(linked, favoritesOrderings(*statsrc, out.activity), &out.client);
                out.apps = favoriteAppIds(out.resources);
                if (!out.apps.isEmpty()) {
                    out.source = Favorites::Plasma;
                    return out;
                }
            }
        }
        out.source = Favorites::Placeholder;
        for (const QString &id : settings->favoriteApps()) {
            if (KService::serviceByStorageId(id)) {
                out.apps << id;
            }
        }
        return out;
    }

    QStringList favoriteApps() const
    {
        return favorites().apps;
    }

    /// SetFavorite into Plasma's favorites: links or unlinks through
    /// kactivitymanagerd and saves the order as the launchers do. The
    /// placeholder ring becomes Plasma's favorites as `apps` lists them.
    /// False (nothing changed) when kactivitymanagerd does not answer.
    bool setPlasmaFavorite(const Favorites &now, const QString &id, bool on, const QStringList &apps)
    {
        QStringList resources = now.resources;
        if (now.source == Favorites::Placeholder) {
            resources.clear();
            for (const QString &a : apps) {
                if (!linkFavorite(favoriteResourceOf(a), true)) {
                    if (resources.isEmpty()) {
                        qWarning("tick-tock-home: kactivitymanagerd did not answer; Favorites go to ticktockrc");
                        return false;
                    }
                    continue;
                }
                resources << favoriteResourceOf(a);
            }
        } else if (on) {
            if (!linkFavorite(favoriteResourceOf(id), true)) {
                qWarning("tick-tock-home: kactivitymanagerd did not answer; Favorites go to ticktockrc");
                return false;
            }
            resources << favoriteResourceOf(id);
        } else {
            // Every stored favorite that is this app: "preferred://browser"
            // too, when the app is the default browser.
            for (const QString &r : now.resources) {
                if (favoriteAppIds({r}).contains(id)) {
                    if (!linkFavorite(r, false)) {
                        qWarning("tick-tock-home: kactivitymanagerd did not answer; Favorites go to ticktockrc");
                        return false;
                    }
                    resources.removeAll(r);
                }
            }
        }
        const KSharedConfigPtr statsrc = KSharedConfig::openConfig(u"kactivitymanagerd-statsrc"_s);
        statsrc->reparseConfiguration();
        saveFavoritesOrder(*statsrc, resources, now.activity, now.client);
        return true;
    }

    /// Puts the hidden window on `screen` (none: where it is), on a new
    /// Wayland surface: a surface shown again on another output keeps the
    /// scale it had (KWin sends no new fractional scale for it), so a pie
    /// moved from a 1.25 output to a 1.0 one was drawn at 1.25 and scaled
    /// down there, unevenly. The layer-shell settings stay on the QWindow.
    /// The new surface takes its output from the window's geometry when it
    /// is created (Qt picks the screen under it), so the geometry moves too,
    /// and LayerShellQt is told the output where it can be (6.6 and later).
    /// A surface is also made anew on the same screen when that output's
    /// geometry changed since (a new scale changes its logical size, and the
    /// old surface would keep the old scale).
    void moveTo(QScreen *screen)
    {
        if (screen && (m_window->screen() != screen || (m_window->handle() && screen->geometry() != m_surfaceGeometry))) {
            m_window->hide();
            m_window->destroy();
            m_window->setScreen(screen);
            m_window->setGeometry(screen->geometry());
#ifdef TICKTOCK_HOME_LAYERSHELL_SCREEN
            LayerShellQt::Window::get(m_window)->setScreen(screen);
#endif
        }
    }

    /// The first summon's own work, done once at start while nobody waits
    /// (HS-13): the window's first surface and frame, the output's scale
    /// (showWindow), and the ring's items, made and drawn for the first time.
    /// The home menu is rehearsed (Home.qml, rehearse()) on this window for a
    /// frame or two, then the window is hidden; it keeps its surface, its
    /// scale and what was drawn. Nobody can tell: the surface takes no
    /// keyboard and no pointer, the ring's opacity rounds to nothing, it makes
    /// no sound, and it is no open pie (the engine's `rehearsal`: it never
    /// owns org.ticktock.ActivePie, so no other pie closes and Meta is not
    /// held back). On the output in use, where Meta would open the pie now: a
    /// first summon on another one makes a new surface there (moveTo), with
    /// the ring's items still warm. Not done with an engine that has no
    /// rehearsal, nor with a pie open.
    void warmUp(const QString &json)
    {
        if (m_controller->metaObject()->indexOfProperty("rehearsal") < 0) {
            qInfo("tick-tock-home: no warm-up: this engine has no rehearsal");
            return;
        }
        // KWin names it (the one the pointer is on). Qt cannot say which is
        // Plasma's primary output on Wayland: its primaryScreen() is the first
        // one it was told of.
        const QDBusMessage call = QDBusMessage::createMethodCall(u"org.kde.KWin"_s, u"/KWin"_s, u"org.kde.KWin"_s, u"activeOutputName"_s);
        auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call, 2000), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, json](QDBusPendingCallWatcher *w) {
            w->deleteLater();
            const QDBusPendingReply<QString> name = *w;
            QScreen *target = QGuiApplication::primaryScreen();
            for (QScreen *s : QGuiApplication::screens()) {
                if (!name.isError() && s->name() == name.value()) {
                    target = s;
                }
            }
            warmUpOn(target, json);
        });
    }
    void warmUpOn(QScreen *output, const QString &json)
    {
        if (isOpen() || m_window->isVisible()) {
            return; // a summon was quicker
        }
        m_warming = true;
        m_warmJson = json;
        m_warmClock.start();
        LayerShellQt::Window::get(m_window)->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone);
        m_window->setFlag(Qt::WindowTransparentForInput, true);
        moveTo(output);
        m_window->show();
        QScreen *screen = m_window->screen();
        m_surfaceGeometry = screen ? screen->geometry() : QRect();
        // The output's scale first, as in showWindow(), without waiting in
        // place: the ring is then drawn at the scale it will be shown at.
        m_scaleKnown = !screen || screen->devicePixelRatio() <= 1.0;
        m_warmScale.start(m_scaleKnown ? 0 : 250);
        QTimer::singleShot(5000, this, [this] {
            endWarmUp("given up: no frame");
        });
    }
    void rehearse()
    {
        if (!m_warming) {
            return;
        }
        m_scaleKnown = true;
        QMetaObject::invokeMethod(m_root, "rehearse", Q_ARG(QVariant, m_warmJson));
        // The first frame synchronized with the ring in it, once it is drawn.
        connect(m_window, &QQuickWindow::beforeSynchronizing, this, [this] {
            connect(m_window, &QQuickWindow::frameSwapped, this, [this] {
                QMetaObject::invokeMethod(this, [this] {
                    if (m_warming) {
                        const QString said = m_root->property("rehearsalSaid").toString();
                        qInfo("tick-tock-home: warming up: the ring drawn out of sight on %s (device pixel ratio %s), %s", qPrintable(screenName()),
                              qPrintable(QString::number(m_window->devicePixelRatio())),
                              said.isEmpty() ? "nothing announced" : qPrintable(u"announced \"%1\""_s.arg(said)));
                        // Test hook: stays so for a while, for a test to look.
                        QTimer::singleShot(qEnvironmentVariableIntValue("TICKTOCK_WARMUP_HOLD_MS"), this, [this] {
                            endWarmUp("drawn");
                        });
                    }
                }, Qt::QueuedConnection);
            }, Qt::ConnectionType(Qt::DirectConnection | Qt::SingleShotConnection));
        }, Qt::ConnectionType(Qt::DirectConnection | Qt::SingleShotConnection));
        m_window->update();
    }
    /// Takes the rehearsal away and gives the window its keyboard and pointer
    /// back, for the pie. Every summon does this first.
    void endWarmUp(const char *why)
    {
        if (!m_warming) {
            return;
        }
        m_warming = false;
        m_warmScale.stop();
        QMetaObject::invokeMethod(m_root, "endRehearsal");
        m_window->hide();
        m_window->setFlag(Qt::WindowTransparentForInput, false);
        LayerShellQt::Window::get(m_window)->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityExclusive);
        m_warmJson.clear();
        qInfo("tick-tock-home: warmed up in %lld ms (%s)", m_warmClock.elapsed(), why);
    }

    /// Logs how a control opened: when its first frame and its last one (the
    /// opening's motion is over: nothing was drawn for 100 ms after it) were
    /// on their way to the compositor, and the longest wait between two.
    void noteOpened()
    {
        disconnect(m_frameWatch);
        QList<qint64> frames;
        {
            const QMutexLocker lock(&m_framesMutex);
            frames.swap(m_frames);
        }
        if (frames.isEmpty()) {
            return;
        }
        qint64 last = frames.first();
        qint64 longest = 0;
        qsizetype count = 1;
        for (; count < frames.size() && frames[count] - last < 100000; ++count) {
            longest = std::max(longest, frames[count] - last);
            last = frames[count];
        }
        QObject *controls = m_root->property("controls").value<QObject *>();
        QObject *reel = controls ? controls->property("reel").value<QObject *>() : nullptr;
        qInfo("tick-tock-home: that %s%s: there %lld ms after the choice, first frame drawn at %.1f ms, last at %.1f ms (%lld frames, longest wait %.1f ms)",
              qPrintable(m_openedType.isEmpty() ? u"control"_s : m_openedType),
              reel ? qPrintable(u" of %1"_s.arg(reel->property("count").toInt())) : "", m_openedAfter, frames.first() / 1000.0, last / 1000.0,
              qlonglong(count), longest / 1000.0);
    }

    /// Logs where a summon's time went, once its first frame is on its way to
    /// the compositor: the surface, the menu and the pie's items (together
    /// the summon line's time), and the frame, which that line leaves out.
    void noteFirstFrame(qint64 surface, qint64 menu, qint64 pie)
    {
        const QElapsedTimer clock = m_clock;
        // From the render thread: the first frame synchronized after the
        // pie's items were made, not one already under way.
        connect(m_window, &QQuickWindow::beforeSynchronizing, this, [this, clock, surface, menu, pie] {
            connect(m_window, &QQuickWindow::frameSwapped, this, [clock, surface, menu, pie] {
                qInfo("tick-tock-home: that summon: surface %lld ms, menu %lld ms, pie %lld ms, first frame drawn at %lld ms", surface, menu, pie,
                      clock.elapsed());
            }, Qt::ConnectionType(Qt::DirectConnection | Qt::SingleShotConnection));
        }, Qt::ConnectionType(Qt::DirectConnection | Qt::SingleShotConnection));
    }

    /// Runs `then` on this thread once a frame that has what is there now
    /// was handed to the compositor.
    void afterNextFrame(const std::function<void()> &then)
    {
        connect(m_window, &QQuickWindow::beforeSynchronizing, this, [this, then] {
            connect(m_window, &QQuickWindow::frameSwapped, this, [this, then] {
                QMetaObject::invokeMethod(this, then, Qt::QueuedConnection);
            }, Qt::ConnectionType(Qt::DirectConnection | Qt::SingleShotConnection));
        }, Qt::ConnectionType(Qt::DirectConnection | Qt::SingleShotConnection));
    }

    /// Shows the window. A new surface on an output scaled above 1 is first
    /// drawn at the output's whole-number scale (2 on a 1.25 output) until
    /// the compositor's fractional scale arrives, about 100 ms later; the
    /// first pie after start or after a move was drawn so and scaled down,
    /// unevenly. So for a new surface there the pie waits for that scale:
    /// until the device pixel ratio has stopped changing for 30 ms (KWin
    /// sends 150, 120, 150 in a few ms), at most 250 ms. A surface already
    /// shown there has its scale, and does not wait.
    void showWindow()
    {
        const bool fresh = !m_window->handle() || !m_scaleKnown;
        m_window->show();
        QScreen *screen = m_window->screen();
        if (screen) {
            m_surfaceGeometry = screen->geometry();
        }
        m_scaleKnown = true; // once this returns
        if (!fresh || !screen || screen->devicePixelRatio() <= 1.0) {
            return;
        }
        QElapsedTimer waited;
        waited.start();
        QEventLoop loop;
        QTimer quiet;
        quiet.setSingleShot(true);
        quiet.setInterval(30);
        connect(&quiet, &QTimer::timeout, &loop, &QEventLoop::quit);
        QTimer cap;
        cap.setSingleShot(true);
        connect(&cap, &QTimer::timeout, &loop, &QEventLoop::quit);
        cap.start(250);
        m_scaleQuiet = &quiet;
        loop.exec(QEventLoop::ExcludeUserInputEvents);
        m_scaleQuiet = nullptr;
        qInfo("tick-tock-home: a new surface on %s: waited %lld ms for the output's scale, device pixel ratio %s", qPrintable(screenName()),
              waited.elapsed(), qPrintable(QString::number(m_window->devicePixelRatio())));
    }

    // The home menu as every way in shows it: arranged by the person's full
    // order, with the fan's and corner's orders on it for the engine to apply
    // when it opens as one (tick-tock-themes, docs/pie-layouts.md).
    ticktock::pieengine::Menu currentHomeMenu()
    {
        ticktock::pieengine::Menu menu = homeMenu(environment());
        ticktock::pieengine::applyPieLayouts(menu, "home");
        return menu;
    }

    /// What the Music slice is about: only the fields musicSlice() reads.
    HomeEnvironment musicNow() const
    {
        HomeEnvironment env;
        env.musicPlayer = m_media && m_media->property("available").toBool();
        env.musicPlayerName = m_media ? m_media->property("playerName").toString().toStdString() : std::string();
        // As System Settings' Default Applications finds the music player.
        if (const KService::Ptr app = KApplicationTrader::preferredService(u"audio/mpeg"_s)) {
            env.musicApp = app->name().toStdString();
        }
        return env;
    }
    /// The slice's state in words, also a test hook's (Music).
    QString musicState() const
    {
        if (m_media && m_media->property("available").toBool()) {
            return u"player"_s;
        }
        const QString app = QString::fromStdString(musicNow().musicApp);
        return app.isEmpty() ? u"none"_s : u"app "_s + app;
    }
    void noteAction(const QStringList &path, const QString &type, const QVariantMap &args)
    {
        m_lastAction = type;
        for (auto it = args.begin(); it != args.end(); ++it) {
            m_lastAction += u' ' + it.key() + u'=' + it.value().toString();
        }
        qInfo("tick-tock-home: %s (%s)", qPrintable(m_lastAction), qPrintable(path.join(u'/')));
    }
    /// Starts the default music app. The pie that asked stays open until
    /// `told` says how it went (an action that stays): empty, or why not.
    void openMusicApp(const std::function<void(const QString &error)> &told)
    {
        const auto tell = [told](const QString &error) {
            if (!error.isEmpty()) {
                qWarning("tick-tock-home: Music: %s", qPrintable(error));
            }
            told(error);
        };
        const KService::Ptr app = KApplicationTrader::preferredService(u"audio/mpeg"_s);
        if (!app) {
            tell(u"No music app"_s);
            return;
        }
        auto *job = new KIO::ApplicationLauncherJob(app);
        connect(job, &KJob::result, this, [tell, job, name = app->name()] {
            tell(job->error() ? u"%1 did not start"_s.arg(name) : QString()); // PLACEHOLDER words
        });
        job->start();
    }

    HomeEnvironment environment()
    {
        HomeSettings::self()->load();
        m_root->setProperty("typeToSearch", HomeSettings::self()->typeToSearch());
        HomeEnvironment env = musicNow();
        // The person's arrangement (written by Tick-Tock's System Settings
        // pages only; the load() above reread the file, so each summon has it).
        for (const QString &entry : HomeSettings::self()->config()->group(u"Layouts"_s).readEntry("home", QStringList())) {
            env.layout.push_back(entry.toStdString());
        }
        // Apps as Plasma's launcher lists them: KDE's menu tree (kdemenu.h),
        // kept until KService's database changes.
        const InstalledApps::Found &installed = m_installed.now();
        env.apps = installed.apps;
        env.systemSettings = installed.systemSettings;
        env.settingsModules = installed.settingsModules;
        noteApps(env.apps.size(), installed.fromMenu);

        const Favorites favs = favorites();
        for (const QString &id : favs.apps) {
            env.favorites.push_back(id.toStdString());
        }
        noteFavorites(favs);

        env.recentApps = recentApps(env.recentKnown);
        env.windowOverview = QDBusConnection::sessionBus().interface()
            && QDBusConnection::sessionBus().interface()->isServiceRegistered(u"org.ticktock.Windows"_s).value();
        env.contextPies = QDBusConnection::sessionBus().interface()
            && QDBusConnection::sessionBus().interface()->isServiceRegistered(u"org.ticktock.ContextPies"_s).value();

        if (const KService::Ptr fm = KApplicationTrader::preferredService(u"inode/directory"_s)) {
            env.fileManager = appIdOf(fm).toStdString();
        }

        env.power.lock = m_session.canLock();
        env.power.logout = m_session.canLogout();
        env.power.sleep = m_session.canSuspend();
        env.power.hibernate = m_session.canHibernate();
        env.power.restart = m_session.canReboot();
        env.power.shutdown = m_session.canShutdown();
        if (m_dryRun) {
            // Tests without logind or a screen locker still see every slot
            // they can try; nothing runs (see run()).
            env.power = PowerCapabilities{};
        }
        return env;
    }

    QQuickWindow *m_window;
    ShortcutOwner *m_shortcutOwner = nullptr;
    ClipboardService *m_clipboard = nullptr;
    bool m_clipboardOpen = false; ///< The open pie is the clipboard reel or an entry's pie.
    bool m_pasteAfterClose = false; ///< A pick: Shift+Insert once the window is gone.
    QPoint m_clipboardPoint; ///< Where the clipboard reel opened, global.
    bool m_metaArmed = false;
    struct SearchReturn {
        QString query;
        QPoint point; ///< Where the home pie was, global compositor coordinates.
    };
    std::optional<SearchReturn> m_searchReturn; ///< LW-56; any summon forgets it. ///< Meta is down with no other key since (HS-18).
    QObject *m_root;
    QObject *m_controller;
    QObject *m_input;
    QObject *m_search;
    QObject *m_media = nullptr; ///< tick-tock-controls' MediaPlayerSource (Media.qml), if installed.
    QString m_musicShown; ///< musicState() when the pie's menu was last built.
    bool m_hosts = false; ///< Another component asked for HostMenu: it hears MenuItemChanged.
    const bool m_dryRun;
    bool m_watchingSycoca = false;
    InstalledApps m_installed{offeredSettingsModules()};
    MenuDocument m_document; ///< The home menu's.
    MenuDocument m_documentForOthers; ///< Menu()'s.
    QTimer m_loadSearch; ///< loadSearch(), and again while a pie is open.
    QTimer m_prepare; ///< After a pie closed: prepareMenu(), while nobody waits.
    qsizetype m_appsNoted = -1;
    bool m_appsFromMenuNoted = false;
    bool m_sycocaAsked = false;
    QRect m_surfaceGeometry; ///< The output's geometry when the pie's surface was last shown (moveTo).
    QElapsedTimer m_chosen; ///< Since the last release or key on the pie's window.
    QString m_openedType; ///< The control open in the pie's place.
    qint64 m_openedAfter = 0;
    QMutex m_framesMutex;
    QList<qint64> m_frames; ///< When each frame of its opening was swapped, microseconds after m_chosen.
    QMetaObject::Connection m_frameWatch;
    QTimer m_openingDone;
    bool m_scaleKnown = false; ///< The surface has had its output's scale (showWindow, warmUp).
    bool m_warmed = false; ///< The one warm-up of this run was tried.
    bool m_warming = false; ///< The window is shown for it, out of sight.
    bool m_activitiesAnswered = false; ///< startActivityManager() has its answer.
    QString m_warmJson;
    QElapsedTimer m_warmClock;
    QTimer m_warmScale; ///< Until the output's scale is there; then rehearse().
    QTimer *m_scaleQuiet = nullptr; ///< While showWindow() waits for the output's scale.
    QStringList m_favoritesNoted; ///< The Favorites ring's apps last told (FavoritesChanged).
    int m_favoritesSourceNoted = -1;

    /// Logs where the Favorites ring's apps come from when that changes.
    void noteFavorites(const Favorites &favs)
    {
        m_favoritesNoted = favs.apps;
        if (favs.source == m_favoritesSourceNoted) {
            return;
        }
        m_favoritesSourceNoted = favs.source;
        const char *from = favs.source == Favorites::TickTock ? "ticktockrc [Home] FavoriteApps"
            : favs.source == Favorites::Plasma                ? "Plasma's launcher favorites"
                                                              : "the placeholder list (no Plasma favorites)";
        qInfo("tick-tock-home: Favorites: %lld apps from %s", qlonglong(favs.apps.size()), from);
    }

    /// Logs what Apps holds when it changes. With no app at all, KService's
    /// database is missing or empty (a first login under new XDG paths):
    /// ask kbuildsycoca6 for it once, as kded would; databaseChanged then
    /// builds the menu again.
    void noteApps(qsizetype count, bool fromMenu)
    {
        if (count == m_appsNoted && fromMenu == m_appsFromMenuNoted) {
            return;
        }
        m_appsNoted = count;
        m_appsFromMenuNoted = fromMenu;
        const QByteArray prefix = qgetenv("XDG_MENU_PREFIX");
        if (fromMenu) {
            qInfo("tick-tock-home: Apps: %lld apps from KDE's menu (%sapplications.menu)", qint64(count), prefix.constData());
        } else {
            qWarning("tick-tock-home: Apps: KDE's menu (%sapplications.menu) lists no app; %lld apps from KService instead", prefix.constData(),
                     qint64(count));
        }
        if (count == 0 && !m_sycocaAsked && !m_dryRun) {
            m_sycocaAsked = true;
            qWarning("tick-tock-home: no app in KService's database; asking kbuildsycoca6 for it");
            QProcess::startDetached(u"kbuildsycoca6"_s, {});
        }
    }
    WindowInfo m_windowInfo;
    SessionManagement m_session;
    QElapsedTimer m_clock;
    QString m_lastSummon;
    QPoint m_homePoint; ///< Where the home pie was summoned, global compositor coordinates (Context).
    QString m_lastAction;
};

namespace
{
int signalPipe[2] = {-1, -1};

void onSignal(int)
{
    const char c = 1;
    [[maybe_unused]] const auto n = ::write(signalPipe[1], &c, 1);
}

// `tick-tock-home --give-back-shortcuts`: run at the start of a plain Plasma
// session (its autostart entry). Gives back Meta and Meta+T when a Tick-Tock
// session's tick-tock-home could not (shortcutowner.h). Does nothing in the
// Tick-Tock session, or while tick-tock-home runs.
int giveBackShortcuts(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (qgetenv("PLASMA_DEFAULT_SHELL") == "org.ticktock.desktop") {
        return 0; // the Tick-Tock session: tick-tock-home owns them there
    }
    auto *bus = QDBusConnection::sessionBus().interface();
    if (bus && bus->isServiceRegistered(u"org.ticktock.Home"_s).value()) {
        return 0;
    }
    if (!ShortcutOwner::hasRecord()) {
        return 0;
    }
    return ShortcutOwner().giveBack() ? 0 : 1;
}
} // namespace

int main(int argc, char **argv)
{
    // Every mode reads ticktockrc [Home], so the old file moves first.
    TickTockHome::migrateOldSettings();
    for (int i = 1; i < argc; ++i) {
        if (qstrcmp(argv[i], "--give-back-shortcuts") == 0) {
            return giveBackShortcuts(argc, argv);
        }
        if (qstrcmp(argv[i], "--describe-shortcuts") == 0) { // for tests
            QCoreApplication app(argc, argv);
            std::printf("%s\n", qPrintable(ShortcutOwner().describe()));
            return 0;
        }
    }

    // QApplication, not QGuiApplication: what KRunner runs goes through KIO,
    // whose dialogs (choosing an app for a web search, errors) are widgets.
    QApplication app(argc, argv);
    app.setApplicationName(u"tick-tock-home"_s);
    app.setDesktopFileName(u"org.ticktock.Home"_s);
    app.setQuitOnLastWindowClosed(false);
    // A service that lives on with its window hidden: KIO's launch jobs hold
    // an event loop locker, and releasing it would otherwise quit the app.
    app.setQuitLockEnabled(false);
#ifdef TICKTOCK_HOME_HAS_KCRASH
    // Restarted after a crash, as plasmashell is: the new run unblocks the
    // global shortcuts a pie may have left blocked and takes Meta again
    // (shortcutowner.h).
    // A crash loop stays down: 3 restarts within 60 s and this run no longer
    // arms the restart (tick-tock-pie-engine's docs/crashguard.md, the one
    // rule every Tick-Tock program uses); DrKonqi still reports.
    KCrash::initialize();
    if (TickTock::CrashGuard::allowAutoRestart(u"home"_s)) {
        KCrash::setFlags(KCrash::AutoRestart);
    } else {
        qWarning("tick-tock-home: restarted 3 times within 60 s; KCrash auto-restart is off for this run, so the next crash stays down");
    }
#endif

    QQmlApplicationEngine engine;
    // The clipboard history (clipboardservice.h): kept from the start, so
    // Meta+V has what was copied since login. Its thumbnails come from memory.
    auto *thumbnails = new ClipboardThumbnails; // the engine owns it
    engine.addImageProvider(QString::fromLatin1(ClipboardService::ImageProvider), thumbnails);
    ClipboardService clipboard(thumbnails);
    engine.load(QUrl(u"qrc:/qt/qml/org/ticktock/homeapp/Home.qml"_s));
    if (engine.rootObjects().isEmpty()) {
        qCritical("tick-tock-home: could not load the pie window (are org.ticktock.pieengine, org.ticktock.input, org.ticktock.controls, org.ticktock.themes and org.ticktock.homesearch installed?)");
        return 1;
    }
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());

    // A full-screen overlay that takes all input while the pie is open (rule 1.11).
    auto *layer = LayerShellQt::Window::get(window);
    layer->setLayer(LayerShellQt::Window::LayerOverlay);
    layer->setAnchors(LayerShellQt::Window::Anchors(LayerShellQt::Window::AnchorTop | LayerShellQt::Window::AnchorBottom | LayerShellQt::Window::AnchorLeft
                                                    | LayerShellQt::Window::AnchorRight));
    layer->setExclusiveZone(-1);
    layer->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityExclusive);
    layer->setScope(HomeScope);

    HomeHost host(window, window);
    host.setClipboard(&clipboard);
    auto bus = QDBusConnection::sessionBus();
    bool registered = bus.registerObject(u"/Home"_s, &host, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals | QDBusConnection::ExportAllProperties);
    // After a crash KCrash starts this run while the crashed one still owns
    // the name for a moment: wait for it to go, up to 10 s.
    for (int i = 0; registered && i < 50 && !bus.registerService(u"org.ticktock.Home"_s); ++i) {
        registered = i < 49;
        QThread::msleep(200);
    }
    if (!registered) {
        qCritical("tick-tock-home: cannot register on the session bus: %s", qPrintable(bus.lastError().message()));
        return 1;
    }
    qInfo("tick-tock-home: ready; Meta calls org.ticktock.Home /Home SummonAt");

    // Meta and Meta+T while this runs (shortcutowner.h): taken now, again
    // when plasmashell or kglobalaccel (KWin) start after us, given back on
    // exit, including on SIGTERM, SIGINT and SIGHUP (logout).
    ShortcutOwner shortcuts;
    // Unblocked first: a run that crashed with a pie open left them blocked.
    shortcuts.blockGlobalShortcuts(false);
    shortcuts.takeOver();
    // While a pie is open, the desktop's global shortcuts wait (rule 1.11),
    // so the pie's quick-selects reach it (shortcutowner.h).
    QObject *controller = window->property("controller").value<QObject *>();
    shortcuts.watchPie(controller, window->property("search").value<QObject *>());
    host.setShortcutOwner(&shortcuts);
    QTimer::singleShot(300, &host, &HomeHost::prewarm);
    QDBusServiceWatcher watcher(u"org.kde.plasmashell"_s, bus, QDBusServiceWatcher::WatchForRegistration);
    watcher.addWatchedService(u"org.kde.kglobalaccel"_s);
    QTimer retake;
    retake.setSingleShot(true);
    retake.setInterval(2000); // let plasmashell register its actions first
    QObject::connect(&retake, &QTimer::timeout, &shortcuts, &ShortcutOwner::takeOver);
    QObject::connect(&watcher, &QDBusServiceWatcher::serviceRegistered, &retake, qOverload<>(&QTimer::start));
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &shortcuts, [&shortcuts] {
        shortcuts.blockGlobalShortcuts(false);
        shortcuts.giveBack();
    });
    if (::socketpair(AF_UNIX, SOCK_STREAM, 0, signalPipe) == 0) {
        auto *notifier = new QSocketNotifier(signalPipe[0], QSocketNotifier::Read, &app);
        QObject::connect(notifier, &QSocketNotifier::activated, &app, [] {
            char c;
            [[maybe_unused]] const auto n = ::read(signalPipe[0], &c, 1);
            QCoreApplication::quit();
        });
        struct sigaction sa = {};
        sa.sa_handler = onSignal;
        sigemptyset(&sa.sa_mask);
        sa.sa_flags = SA_RESTART;
        for (int sig : {SIGTERM, SIGINT, SIGHUP}) {
            ::sigaction(sig, &sa, nullptr);
        }
    }
    return app.exec();
}

#include "main.moc"
