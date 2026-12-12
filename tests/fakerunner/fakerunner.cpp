// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A KRunner runner for renderer_test: for "qqtest" it answers in two bursts,
// "qqtest alpha", then 600 ms later "qqtest zulu", ranked above it, so the
// model's rows move under a list that is still showing the first burst
// (HS-02). What it runs is left in the application's "fakeRunnerRan".

#include <KPluginFactory>
#include <KRunner/AbstractRunner>
#include <KRunner/Action>
#include <KRunner/QueryMatch>
#include <KRunner/RunnerContext>

#include <QCoreApplication>
#include <QThread>

#include <optional>

class FakeRunner : public KRunner::AbstractRunner
{
    Q_OBJECT

public:
    FakeRunner(QObject *parent, const KPluginMetaData &metaData)
        : KRunner::AbstractRunner(parent, metaData)
    {
    }

    void match(KRunner::RunnerContext &context) override
    {
        if (context.query() == QLatin1String("qqempty")) {
            // A match with no title (as KWin's windows runner gives for a
            // window not named yet), and one with a title (LW-64).
            context.addMatches({make(QStringLiteral("untitled"), 0.9, QString()), make(QStringLiteral("named"), 0.5)});
            return;
        }
        if (context.query() == QLatin1String("qqactions")) {
            // A match with an action of its own, so the overlay shows its
            // "Open" and "Copy" buttons (rule 2.46; Phase 7.1's roles).
            KRunner::QueryMatch m = make(QStringLiteral("actions"), 0.9);
            m.setActions({KRunner::Action(QStringLiteral("copy"), QStringLiteral("edit-copy"), QStringLiteral("Copy"))});
            context.addMatch(m);
            return;
        }
        if (context.query() != QLatin1String("qqtest")) {
            return;
        }
        context.addMatch(make(QStringLiteral("alpha"), 0.5));
        QThread::msleep(600);
        if (context.isValid()) {
            context.addMatch(make(QStringLiteral("zulu"), 0.9));
        }
    }

    void run(const KRunner::RunnerContext &, const KRunner::QueryMatch &match) override
    {
        QCoreApplication::instance()->setProperty("fakeRunnerRan", match.text());
    }

private:
    KRunner::QueryMatch make(const QString &name, qreal relevance, const std::optional<QString> &text = std::nullopt)
    {
        KRunner::QueryMatch m(this);
        m.setId(name);
        m.setText(text.value_or(QStringLiteral("qqtest ") + name));
        m.setRelevance(relevance);
        m.setCategoryRelevance(KRunner::QueryMatch::CategoryRelevance::Moderate);
        return m;
    }
};

K_PLUGIN_CLASS_WITH_JSON(FakeRunner, "fakerunner.json")

#include "fakerunner.moc"
