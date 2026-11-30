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
#include <QTimer>

#include <cstdio>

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
    QGuiApplication app(argc, argv);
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
        QObject::connect(&settle, &QTimer::timeout, &loop, &QEventLoop::quit);
        QObject::connect(&model, &KRunner::ResultsModel::queryingChanged, &loop, [&] {
            if (!model.querying()) {
                settle.start(300);
            }
        });
        QTimer::singleShot(5000, &loop, &QEventLoop::quit);
        settle.start(1500);
        loop.exec();
        std::printf("query\t%s\t%lld ms\t%d rows\n", qPrintable(query), t.elapsed(), model.rowCount());
        dump(model, {}, 0);
        std::fflush(stdout);
    }
    return 0;
}
