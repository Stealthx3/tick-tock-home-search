// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "shortcutowner.h"

#include "homesettings.h"

#include <KConfigGroup>
#include <KSharedConfig>

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QKeySequence>

using namespace Qt::StringLiterals;

namespace
{
const QString service = u"org.kde.kglobalaccel"_s;
const QString path = u"/kglobalaccel"_s;
const QString interface = u"org.kde.KGlobalAccel"_s;

// Our own shortcut: the one the tick-tock-home KWin script registers
// (kwinscript/contents/code/main.js), in KWin's component.
const QStringList ours = {u"kwin"_s, u"tick-tock-home"_s, u"KWin"_s, u"Tick-Tock: open the home pie"_s};
// The same script's Meta+V: the clipboard reel (clipboardservice.h).
const QStringList ourClipboard = {u"kwin"_s, u"tick-tock-clipboard"_s, u"KWin"_s, u"Tick-Tock: clipboard history"_s};

// The keys taken: Meta opens the home pie (rule 1.2); Meta+T is the Table
// slice's quick-select (plate p. 58), handled inside the open pie, so it is
// only freed, not registered; Meta+V opens the clipboard reel (Klipper's in
// Plasma, which does not run in a Tick-Tock session).
const QStringList taken = {u"Meta"_s, u"Meta+T"_s, u"Meta+V"_s};

// Actions that hold one of those keys by default in Plasma. When one of them
// registers after we started (plasmashell starting after tick-tock-home), it
// does not get the key at all, so nothing would be written down to give back;
// these are written down from their defaults instead.
const QList<QStringList> knownHolders = {
    {u"plasmashell"_s, u"activate application launcher"_s, u"plasmashell"_s, u"Activate Application Launcher"_s},
    {u"kwin"_s, u"Edit Tiles"_s, u"KWin"_s, u"Toggle Tiles Editor"_s},
    {u"org.kde.klipper"_s, u"show-on-mouse-pos"_s, u"Clipboard"_s, u"Show Clipboard Items at Mouse Position"_s},
};

QDBusMessage call(const QString &method, const QVariantList &args)
{
    QDBusMessage m = QDBusMessage::createMethodCall(service, path, interface, method);
    m.setArguments(args);
    return QDBusConnection::sessionBus().call(m, QDBus::Block, 3000);
}

QList<int> keysOf(const QString &method, const QStringList &actionId)
{
    const QDBusReply<QList<int>> reply = call(method, {actionId});
    return reply.isValid() ? reply.value() : QList<int>();
}

bool setKeys(const QStringList &actionId, const QList<int> &keys)
{
    const QDBusMessage reply = call(u"setForeignShortcut"_s, {actionId, QVariant::fromValue(keys)});
    if (reply.type() == QDBusMessage::ErrorMessage) {
        qWarning("tick-tock-home: kglobalaccel refused %s/%s: %s", qPrintable(actionId.value(0)), qPrintable(actionId.value(1)),
                 qPrintable(reply.errorMessage()));
        return false;
    }
    return true;
}

// The actions holding `key`: getGlobalShortcutsByKey's KGlobalShortcutInfo
// structures (uniqueName, friendlyName, componentUniqueName,
// componentFriendlyName, contextUniqueName, contextFriendlyName, keys,
// defaultKeys), as action ids for setForeignShortcut.
QList<QStringList> holdersOf(int key)
{
    QList<QStringList> out;
    const QDBusMessage reply = call(u"getGlobalShortcutsByKey"_s, {key});
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
        return out;
    }
    const QDBusArgument arg = reply.arguments().first().value<QDBusArgument>();
    arg.beginArray();
    while (!arg.atEnd()) {
        QString unique, friendly, component, componentFriendly, context, contextFriendly;
        QList<int> keys, defaults;
        arg.beginStructure();
        arg >> unique >> friendly >> component >> componentFriendly >> context >> contextFriendly >> keys >> defaults;
        arg.endStructure();
        out.append({component, unique, componentFriendly, friendly});
    }
    arg.endArray();
    return out;
}

bool sameAction(const QStringList &a, const QStringList &b)
{
    return a.value(0) == b.value(0) && a.value(1) == b.value(1);
}

KConfigGroup recordGroup()
{
    // ticktockrc [Home][TakenShortcuts] (homesettings.kcfg), one subgroup per
    // action, so written through the settings class's config.
    return HomeSettings::self()->sharedConfig()->group(u"Home"_s).group(u"TakenShortcuts"_s);
}

QString recordName(const QStringList &actionId)
{
    return actionId.value(0) + u" | "_s + actionId.value(1);
}

QString keysText(const QList<int> &keys)
{
    QStringList out;
    for (int k : keys) {
        out << QKeySequence(k).toString(QKeySequence::PortableText);
    }
    return out.join(u',');
}
} // namespace

ShortcutOwner::ShortcutOwner(QObject *parent)
    : QObject(parent)
{
    m_idle.setSingleShot(true);
    const int ms = qEnvironmentVariableIntValue("TICKTOCK_HOME_BLOCK_TIMEOUT_MS");
    m_idle.setInterval(ms > 0 ? ms : 60000);
    connect(&m_idle, &QTimer::timeout, this, [this] {
        if (m_blocked) {
            qInfo("tick-tock-home: a pie has been open %d s with no input; global shortcuts unblocked", m_idle.interval() / 1000);
            blockGlobalShortcuts(false);
        }
    });
}

void ShortcutOwner::watchPie(QObject *pie, QObject *search)
{
    m_pie = pie;
    connect(pie, SIGNAL(changed()), this, SLOT(pieChanged()));
    if (search) {
        connect(search, SIGNAL(changed()), this, SLOT(pieChanged()));
    }
}

int ShortcutOwner::keyCode(const QString &sequence)
{
    const QKeySequence seq = QKeySequence::fromString(sequence, QKeySequence::PortableText);
    return seq.isEmpty() ? 0 : seq[0].toCombined();
}

bool ShortcutOwner::available() const
{
    auto *bus = QDBusConnection::sessionBus().interface();
    return bus && bus->isServiceRegistered(service).value();
}

bool ShortcutOwner::hasRecord()
{
    return !recordGroup().groupList().isEmpty();
}

void ShortcutOwner::takeOver()
{
    if (!available()) {
        qWarning("tick-tock-home: kglobalaccel is not running; Meta stays where it is");
        return;
    }
    KConfigGroup record = recordGroup();
    // Write down a key taken from an action before taking it, so that a crash
    // in between still leaves it to give back.
    auto note = [&](const QStringList &actionId, int key) {
        KConfigGroup g = record.group(recordName(actionId));
        QList<int> removed = g.readEntry("Removed", QList<int>());
        if (!removed.contains(key)) {
            removed.append(key);
        }
        g.writeEntry("Action", actionId);
        g.writeEntry("Removed", removed);
        record.sync();
    };

    for (const QString &name : taken) {
        const int key = keyCode(name);
        for (const QStringList &holder : holdersOf(key)) {
            if (sameAction(holder, ours) || sameAction(holder, ourClipboard)) {
                continue;
            }
            QList<int> keys = keysOf(u"shortcut"_s, holder);
            note(holder, key);
            keys.removeAll(key);
            if (setKeys(holder, keys)) {
                qInfo("tick-tock-home: took %s from %s/%s", qPrintable(name), qPrintable(holder.value(0)), qPrintable(holder.value(1)));
            }
        }
        for (const QStringList &holder : knownHolders) {
            if (keysOf(u"defaultShortcut"_s, holder).contains(key) && !keysOf(u"shortcut"_s, holder).contains(key)
                && !record.hasGroup(recordName(holder))) {
                // It registered after us, or we took it in an earlier run
                // whose record is gone: give it its default key back on exit.
                note(holder, key);
            }
        }
    }
    const int meta = keyCode(u"Meta"_s);
    if (!keysOf(u"shortcut"_s, ours).contains(meta)) {
        setKeys(ours, {meta});
    }
    if (keysOf(u"shortcut"_s, ours).contains(meta)) {
        qInfo("tick-tock-home: Meta opens the home pie");
    } else {
        qWarning("tick-tock-home: could not give Meta to the home pie: %s", qPrintable(describe()));
    }
    const int metaV = keyCode(u"Meta+V"_s);
    if (!keysOf(u"shortcut"_s, ourClipboard).contains(metaV)) {
        setKeys(ourClipboard, {metaV});
    }
    if (keysOf(u"shortcut"_s, ourClipboard).contains(metaV)) {
        qInfo("tick-tock-home: Meta+V opens the clipboard reel");
    }
}

bool ShortcutOwner::giveBack()
{
    if (!available()) {
        qWarning("tick-tock-home: kglobalaccel is not running; the taken shortcuts stay written down in ticktockrc [Home][TakenShortcuts]");
        return false;
    }
    KConfigGroup record = recordGroup();
    // Ours first, so the keys are free when they go back.
    setKeys(ours, {});
    setKeys(ourClipboard, {});
    bool ok = true;
    for (const QString &name : record.groupList()) {
        KConfigGroup g = record.group(name);
        const QStringList actionId = g.readEntry("Action", QStringList());
        const QList<int> removed = g.readEntry("Removed", QList<int>());
        if (actionId.size() < 2) {
            g.deleteGroup();
            continue;
        }
        QList<int> keys = keysOf(u"shortcut"_s, actionId);
        // In the order the action's defaults give, when they are known.
        const QList<int> defaults = keysOf(u"defaultShortcut"_s, actionId);
        QList<int> restored;
        for (int k : defaults) {
            if (keys.contains(k) || removed.contains(k)) {
                restored.append(k);
            }
        }
        for (int k : removed + keys) {
            if (!restored.contains(k)) {
                restored.append(k);
            }
        }
        if (setKeys(actionId, restored)) {
            qInfo("tick-tock-home: gave %s back to %s/%s", qPrintable(keysText(removed)), qPrintable(actionId.value(0)), qPrintable(actionId.value(1)));
            g.deleteGroup();
        } else {
            ok = false;
        }
    }
    record.sync();
    return ok;
}

void ShortcutOwner::blockGlobalShortcuts(bool block)
{
    if (block == m_blocked && block) {
        return;
    }
    m_blocked = block;
    QDBusMessage m = QDBusMessage::createMethodCall(service, path, interface, u"blockGlobalShortcuts"_s);
    m.setArguments({block});
    QDBusConnection::sessionBus().asyncCall(m);
}

void ShortcutOwner::pieChanged()
{
    if (!m_pie) {
        return;
    }
    const bool open = m_pie->property("open").toBool();
    if (open) {
        m_idle.start(); // input: the minute starts again
    } else {
        m_idle.stop();
    }
    if (open != m_blocked) {
        blockGlobalShortcuts(open);
    }
}

QString ShortcutOwner::describe() const
{
    QStringList lines;
    QList<QStringList> actions = {ours, ourClipboard};
    for (const QString &name : taken) {
        for (const QStringList &holder : holdersOf(keyCode(name))) {
            bool seen = false;
            for (const QStringList &a : actions) {
                seen = seen || sameAction(a, holder);
            }
            if (!seen) {
                actions.append(holder);
            }
        }
    }
    for (const QStringList &holder : knownHolders) {
        bool seen = false;
        for (const QStringList &a : actions) {
            seen = seen || sameAction(a, holder);
        }
        if (!seen) {
            actions.append(holder);
        }
    }
    for (const QStringList &a : actions) {
        lines << a.value(0) + u'/' + a.value(1) + u'=' + keysText(keysOf(u"shortcut"_s, a));
    }
    return lines.join(u'\n');
}
