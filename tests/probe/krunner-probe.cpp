// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// ticktock-krunner-probe [--single <runner id>] <query>...
// The check-first tool (docs/status.md, "Check first: KRunner"): runs each
// query through KRunner's own ResultsModel, the model KRunner's window and
// Milou use, and prints what it returns, in its order: one line per row with
// the row's depth, category, category relevance, relevance, runner id, match
// id, text, subtext, icon, data, URLs and number of actions. The end-to-end test compares the overlay's
// results with this output ("search returns the same results as KRunner").

#include <KRunner/AbstractRunner>
#include <KRunner/QueryMatch>
#include <KRunner/ResultsModel>
#include <KRunner/RunnerManager>

#include <QElapsedTimer>
#include <QEventLoop>
#include <QGuiApplication>
#ifdef TICKTOCK_PROBE_WIDGETS
#include <QApplication>
#endif
#include <QTimer>

#include <cstdio>
#include <cstdlib>

using namespace Qt::StringLiterals;

static void dump(KRunner::ResultsModel &model, const QModelIndex &parent, int depth)
{
    for (int row = 0; row < model.rowCount(parent); ++row) {
        const QModelIndex i = model.index(row, 0, parent);
        const KRunner::QueryMatch m = model.getQueryMatch(i);
        const QString runner = m.runner() ? m.runner()->id() : QString();
        QStringList urls;
        for (const QUrl &u : m.urls()) {
            urls << u.toString();
        }
        std::printf("%d\t%s\t%g\t%g\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%d\n", depth, qPrintable(i.data(KRunner::ResultsModel::CategoryRole).toString()),
                    i.data(KRunner::ResultsModel::CategoryRelevanceRole).toDouble(), i.data(KRunner::ResultsModel::RelevanceRole).toDouble(),
                    qPrintable(runner), qPrintable(i.data(KRunner::ResultsModel::IdRole).toString()), qPrintable(i.data(Qt::DisplayRole).toString()),
                    qPrintable(i.data(KRunner::ResultsModel::SubtextRole).toString()), qPrintable(m.iconName()),
                    qPrintable(m.data().toString()), qPrintable(urls.join(u' ')), int(m.actions().size()));
        if (model.hasChildren(i)) {
            dump(model, i, depth + 1);
        }
    }
}

int main(int argc, char **argv)
{
#ifdef TICKTOCK_PROBE_WIDGETS
    QApplication app(argc, argv);
#else
    QGuiApplication app(argc, argv);
#endif
    QStringList args = app.arguments().mid(1);
    KRunner::ResultsModel model;
    if (args.size() >= 2 && args.first() == "--single"_L1) {
        model.setSingleRunner(args.at(1));
        args = args.mid(2);
    }
    std::printf("runners:");
    for (KRunner::AbstractRunner *r : model.runnerManager()->runners()) {
        std::printf(" %s", qPrintable(r->id()));
    }
    std::printf("\n");
    for (const QString &query : std::as_const(args)) {
        QElapsedTimer t;
        t.start();
        model.setQueryString(query);
        // Wait for the query to finish, then a little longer for D-Bus runners.
        QEventLoop loop;
        QTimer settle;
        settle.setSingleShot(true);
        QObject::connect(&settle, &QTimer::timeout, &loop, [&] {
            if (model.rowCount() > 0) {
                loop.quit();
            }
        });
        QObject::connect(&model, &KRunner::ResultsModel::queryingChanged, &loop, [&] {
            if (!model.querying()) {
                settle.start(300);
            }
        });
        // The runners load in threads on the first query: on a busy machine
        // they answer late, so wait for an answer (rows, and no query
        // running) for at least 1.5 s, and give up only after 10 s. A query
        // with no results at all therefore takes the full 10 s.
        QTimer poll;
        QObject::connect(&poll, &QTimer::timeout, &loop, [&] {
            if (t.elapsed() >= 1500 && !model.querying() && model.rowCount() > 0 && !settle.isActive()) {
                loop.quit();
            }
        });
        poll.start(250);
        QTimer::singleShot(10000, &loop, &QEventLoop::quit);
        loop.exec();
        std::printf("query\t%s\t%lld ms\t%d rows\n", qPrintable(query), t.elapsed(), model.rowCount());
        dump(model, {}, 0);
        std::fflush(stdout);
    }
    // Everything is printed. Skip the runners' teardown: on Plasma 6.8.3 in
    // a headless session it sometimes crashes in a runner's thread (as in
    // tests/renderer_test.cpp), which would only turn a good answer into a
    // failed exit.
    std::_Exit(0);
}
