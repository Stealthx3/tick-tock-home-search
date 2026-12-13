// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "plasmafavorites.h"

#include "kdemenu.h"

#include <KApplicationTrader>
#include <KConfigGroup>
#include <KService>

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>

#ifdef TICKTOCK_HOME_HAS_ACTIVITIES_STATS
#include <PlasmaActivities/Stats/ResultSet>
#include <PlasmaActivities/Stats/Terms>
#endif

#include <algorithm>
#include <map>

using namespace Qt::StringLiterals;

namespace ticktock::homesearch
{
namespace
{
const QString ActivityManager = u"org.kde.ActivityManager"_s;
const QString GroupPrefix = u"Favorites-"_s;
const QString InstanceMark = u".favorites.instance-"_s;

void appendOnce(QStringList &list, const QStringList &more)
{
    for (const QString &item : more) {
        if (!list.contains(item)) {
            list << item;
        }
    }
}
} // namespace

QString plasmaFavoritesAgent()
{
    return u"org.kde.plasma.favorites.applications"_s;
}

QString tickTockFavoritesClient()
{
    return u"org.ticktock.home"_s;
}

bool plasmaFavoritesReadable()
{
#ifdef TICKTOCK_HOME_HAS_ACTIVITIES_STATS
    return true;
#else
    return false;
#endif
}

QString currentActivity()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.interface() || !bus.interface()->isServiceRegistered(ActivityManager).value()) {
        return {};
    }
    const QDBusMessage call = QDBusMessage::createMethodCall(ActivityManager, u"/ActivityManager/Activities"_s, u"org.kde.ActivityManager.Activities"_s,
                                                             u"CurrentActivity"_s);
    const QDBusReply<QString> reply = bus.call(call, QDBus::Block, 1000);
    return reply.isValid() ? reply.value() : QString();
}

QStringList linkedFavoriteResources(const QString &activity)
{
    QStringList out;
#ifdef TICKTOCK_HOME_HAS_ACTIVITIES_STATS
    namespace Stats = KActivities::Stats;
    using namespace KActivities::Stats::Terms;
    // The activity is passed by id (not ":current"), so the read never waits
    // for kactivitymanagerd: it reads the database file.
    QStringList activities{u":global"_s};
    if (!activity.isEmpty()) {
        activities.prepend(activity);
    }
    const Stats::ResultSet results(Stats::Query(LinkedResources) | Agent(plasmaFavoritesAgent()) | Type::any() | Activity(activities) | Limit(1000));
    for (const Stats::ResultSet::Result &result : results) {
        appendOnce(out, {result.resource()});
    }
#else
    Q_UNUSED(activity)
#endif
    return out;
}

QString normalizedFavorite(const QString &resource)
{
    if (resource.endsWith(".desktop"_L1) && !resource.contains(u':') && !resource.startsWith(u'/')) {
        return u"applications:"_s + resource;
    }
    return resource;
}

QString favoriteResourceOf(const QString &appId)
{
    return u"applications:%1.desktop"_s.arg(appId);
}

QList<FavoritesOrdering> favoritesOrderings(const KConfig &statsrc, const QString &activity)
{
    // Per client: its activity's order, then its global one (Kickoff's own
    // reading of its orders).
    std::map<QString, std::pair<QStringList, QStringList>> byClient;
    const QString ours = GroupPrefix + tickTockFavoritesClient() + u'-';
    for (const QString &group : statsrc.groupList()) {
        if (!group.startsWith(GroupPrefix)) {
            continue;
        }
        const bool global = group.endsWith(u"-global"_s);
        const bool thisActivity = !activity.isEmpty() && group.endsWith(u'-' + activity);
        if (!global && !thisActivity) {
            continue;
        }
        if (!group.contains(InstanceMark) && !group.startsWith(ours)) {
            continue;
        }
        const QString client = group.mid(GroupPrefix.size(), group.size() - GroupPrefix.size() - (global ? 7 : activity.size() + 1));
        QStringList order;
        for (const QString &item : statsrc.group(group).readEntry("ordering", QStringList())) {
            order << normalizedFavorite(item);
        }
        (global ? byClient[client].second : byClient[client].first) = order;
    }
    QList<FavoritesOrdering> out;
    for (const auto &[client, orders] : byClient) {
        FavoritesOrdering o;
        o.client = client;
        const qsizetype mark = client.indexOf(InstanceMark);
        if (mark >= 0) {
            bool ok = false;
            const int n = client.mid(mark + InstanceMark.size()).toInt(&ok);
            o.instance = ok ? n : 0;
        }
        appendOnce(o.order, orders.first);
        appendOnce(o.order, orders.second);
        out << o;
    }
    return out;
}

QStringList orderFavorites(const QStringList &linked, const QList<FavoritesOrdering> &orderings, QString *client)
{
    const FavoritesOrdering *best = nullptr;
    qsizetype bestHeld = 0;
    for (const FavoritesOrdering &o : orderings) {
        const qsizetype held = std::count_if(linked.cbegin(), linked.cend(), [&o](const QString &r) {
            return o.order.contains(normalizedFavorite(r));
        });
        if (held > bestHeld || (held > 0 && held == bestHeld && best && o.instance > best->instance)) {
            best = &o;
            bestHeld = held;
        }
    }
    if (client) {
        *client = best ? best->client : QString();
    }
    QStringList out;
    for (const QString &r : linked) {
        appendOnce(out, {normalizedFavorite(r)});
    }
    std::stable_sort(out.begin(), out.end(), [best](const QString &a, const QString &b) {
        const qsizetype ia = best ? best->order.indexOf(a) : -1;
        const qsizetype ib = best ? best->order.indexOf(b) : -1;
        if (ia == -1 && ib == -1) {
            return a < b;
        }
        if (ia == -1 || ib == -1) {
            return ib == -1;
        }
        return ia < ib;
    });
    return out;
}

KService::Ptr defaultBrowser()
{
    return KApplicationTrader::preferredService(u"x-scheme-handler/http"_s);
}

QStringList favoriteAppIds(const QStringList &resources, const std::function<KService::Ptr()> &browser)
{
    QStringList out;
    for (const QString &resource : resources) {
        const QString r = normalizedFavorite(resource);
        KService::Ptr service;
        if (r.startsWith("preferred:"_L1)) {
            service = browser ? browser() : KService::Ptr();
        } else if (r.startsWith("applications:"_L1)) {
            QString id = r.mid(13);
            id = id.left(id.indexOf(u'?') >= 0 ? id.indexOf(u'?') : id.size());
            service = KService::serviceByStorageId(id);
        }
        if (service && service->isApplication()) {
            appendOnce(out, {appIdOf(service)});
        }
    }
    return out;
}

void saveFavoritesOrder(KConfig &statsrc, const QStringList &resources, const QString &activity, const QString &client)
{
    QStringList clients{tickTockFavoritesClient()};
    if (client.contains(InstanceMark)) {
        clients << client;
    }
    for (const QString &c : clients) {
        for (const QString &a : {activity, u"global"_s}) {
            if (!a.isEmpty()) {
                statsrc.group(GroupPrefix + c + u'-' + a).writeEntry("ordering", resources);
            }
        }
    }
    statsrc.sync();
}

bool linkFavorite(const QString &resource, bool on)
{
    QDBusMessage call = QDBusMessage::createMethodCall(ActivityManager, u"/ActivityManager/Resources/Linking"_s, u"org.kde.ActivityManager.ResourcesLinking"_s,
                                                       on ? u"LinkResourceToActivity"_s : u"UnlinkResourceFromActivity"_s);
    call << plasmaFavoritesAgent() << resource << (on ? u":global"_s : u":any"_s);
    const QDBusMessage reply = QDBusConnection::sessionBus().call(call, QDBus::Block, 2000);
    return reply.type() == QDBusMessage::ReplyMessage;
}

} // namespace ticktock::homesearch
