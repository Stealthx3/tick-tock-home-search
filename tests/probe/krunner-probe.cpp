// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// ticktock-krunner-probe [--no-warm-up] [--single <runner id>] <query>...
// The check-first tool (docs/status.md, "Check first: KRunner"): runs each
// query through KRunner's own ResultsModel, the model KRunner's window and
// Milou use, and prints what it returns, in its order: one line per row with
// the row's depth, category, category relevance, relevance, runner id, match
// id, text, subtext, icon, data, URLs and number of actions. The end-to-end test compares the overlay's
// results with this output ("search returns the same results as KRunner").
// --no-warm-up answers from a cold model (below); only probe-stall.sh uses
// it, to show the race the warm-up closes.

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
    const bool warmUp = args.isEmpty() || args.first() != "--no-warm-up"_L1;
    if (!warmUp) {
        args = args.mid(1);
    }
    if (args.size() >= 2 && args.first() == "--single"_L1) {
        model.setSingleRunner(args.at(1));
        args = args.mid(2);
    }
    std::printf("runners:");
    for (KRunner::AbstractRunner *r : model.runnerManager()->runners()) {
        std::printf(" %s", qPrintable(r->id()));
    }
    std::printf("\n");
    // Asks the model for a query and waits until the answer has settled:
    // the query finished and no row came or went for a second, as the
    // overlay waits (the e2e step 12f reads it when unchanged for a second).
    // The runners load in threads on the first query and a busy machine
    // answers late, so wait at least 1.5 s, and give up only after 10 s (a
    // query with no results at all takes the full 10 s). On Plasma 6.7 the
    // global shortcuts runner answers after the query reports it has
    // finished.
    const auto ask = [&model](const QString &query) {
        QElapsedTimer t;
        t.start();
        model.setQueryString(query);
        QEventLoop loop;
        QTimer quiet;
        quiet.setSingleShot(true);
        quiet.setInterval(1000);
        const auto changed = [&] {
            quiet.start();
        };
        QObject::connect(&model, &QAbstractItemModel::rowsInserted, &loop, changed);
        QObject::connect(&model, &QAbstractItemModel::rowsRemoved, &loop, changed);
        QObject::connect(&model, &QAbstractItemModel::modelReset, &loop, changed);
        QObject::connect(&model, &QAbstractItemModel::layoutChanged, &loop, changed);
        QObject::connect(&model, &KRunner::ResultsModel::queryingChanged, &loop, changed);
        quiet.start();
        QTimer poll;
        QObject::connect(&poll, &QTimer::timeout, &loop, [&] {
            if (t.elapsed() >= 1500 && !model.querying() && model.rowCount() > 0 && !quiet.isActive()) {
                loop.quit();
            }
        });
        poll.start(250);
        QTimer::singleShot(10000, &loop, &QEventLoop::quit);
        loop.exec();
        return t.elapsed();
    };
    // A fresh model's first query is not a whole answer: the global
    // shortcuts runner (krunner_keys) reads kglobalaccel's shortcuts in the
    // background after it loads, and matches only what it has read, so a
    // first query can come back without its rows, and nothing asks again
    // (shell#146's Ubuntu 26.10 leg: "other" without its two rows in four
    // fresh answers, while the overlay's long-lived model had them). The
    // overlay's model is warm, so the probe warms up too: the first query
    // once unprinted, then again from an empty model.
    // The window is short: the runners load when the list above is printed,
    // and krunner_keys's first match comes about 10 ms later. Its list comes
    // from kglobalaccel, which runs inside KWin, so a KWin busy for longer
    // than that (drawing the overlay on a CPU renderer) answers too late.
    // probe-stall.sh stops KWin for 300 ms there: with --no-warm-up the two
    // rows go missing, as on shell's main run 51705611807 (Ubuntu 26.10).
    if (warmUp && !args.isEmpty()) {
        ask(args.first());
        model.clear();
        model.setQueryString(QString());
    }
    for (const QString &query : std::as_const(args)) {
        const qint64 ms = ask(query);
        std::printf("query\t%s\t%lld ms\t%d rows\n", qPrintable(query), ms, model.rowCount());
        dump(model, {}, 0);
        std::fflush(stdout);
    }
    // Everything is printed. Skip the runners' teardown: on Plasma 6.8.3 in
    // a headless session it sometimes crashes in a runner's thread (as in
    // tests/renderer_test.cpp), which would only turn a good answer into a
    // failed exit.
    std::_Exit(0);
}
