// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A KRunner runner for renderer_test: for "qqtest" it answers in two bursts,
// "qqtest alpha", then 600 ms later "qqtest zulu", ranked above it, so the
// model's rows move under a list that is still showing the first burst
// (HS-02). What it runs is left in the application's "fakeRunnerRan".

#include <KPluginFactory>
#include <KRunner/AbstractRunner>
#include <KRunner/QueryMatch>
#include <KRunner/RunnerContext>

#include <QCoreApplication>
#include <QThread>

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
    KRunner::QueryMatch make(const QString &name, qreal relevance)
    {
        KRunner::QueryMatch m(this);
        m.setId(name);
        m.setText(QStringLiteral("qqtest ") + name);
        m.setRelevance(relevance);
        m.setCategoryRelevance(KRunner::QueryMatch::CategoryRelevance::Moderate);
        return m;
    }
};

K_PLUGIN_CLASS_WITH_JSON(FakeRunner, "fakerunner.json")

#include "fakerunner.moc"
