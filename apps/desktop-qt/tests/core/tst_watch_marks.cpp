#include "history/WatchMarks.h"

#include <QTest>

using namespace halo::core;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

WatchMarkTarget episode() {
    return {u"tt1:1:3"_s, u"series:tt1"_s, u"Show"_s, u"https://img/show.jpg"_s};
}

WatchState row(const QString& videoId, qint64 updatedAt, double position = 600.0,
               double duration = 3000.0, bool watched = false) {
    WatchState state;
    state.videoId = videoId;
    state.itemId = u"series:tt1"_s;
    state.positionSec = position;
    state.durationSec = duration;
    state.watched = watched;
    state.name = u"Show"_s;
    state.updatedAt = updatedAt;
    return state;
}

QJsonObject ep(std::optional<int> season, std::optional<int> number) {
    QJsonObject video{{u"id"_s, u"tt1:%1:%2"_s.arg(season ? QString::number(*season) : u"x"_s,
                                                   number ? QString::number(*number) : u"x"_s)}};
    if (season) {
        video.insert(u"season"_s, *season);
    }
    if (number) {
        video.insert(u"episode"_s, *number);
    }
    return video;
}

QStringList ids(const QList<QJsonObject>& videos) {
    QStringList list;
    for (const QJsonObject& video : videos) {
        list << video.value(u"id"_s).toString();
    }
    return list;
}

}  // namespace

class WatchMarksTest : public QObject {
    Q_OBJECT

private slots:
    void markingWatchedKeepsAMeasuredDurationAndFillsThePosition() {
        const WatchState marked =
            watchedRow(episode(), row(u"tt1:1:3"_s, 5, 1200, 2710), 2880.0, 100);
        QCOMPARE(marked.positionSec, 2710.0);
        QCOMPARE(marked.durationSec, 2710.0);
        QVERIFY(marked.watched);
        QCOMPARE(marked.updatedAt, qint64(100));
        QCOMPARE(marked.name, std::optional(u"Show"_s));
        QCOMPARE(marked.poster, std::optional(u"https://img/show.jpg"_s));
    }

    void withoutAMeasuredLengthTheRuntimeStandsInAndNeverAMadeUpOne() {
        QCOMPARE(watchedRow(episode(), std::nullopt, 2880.0, 100).durationSec, 2880.0);
        const WatchState unknown = watchedRow(episode(), std::nullopt, std::nullopt, 100);
        QCOMPARE(unknown.durationSec, 0.0);
        QCOMPARE(unknown.positionSec, 0.0);
        QVERIFY(unknown.watched);
    }

    void aMarkIsAlwaysNewerThanTheRowItReplaces() {
        const WatchState ahead = row(u"tt1:1:3"_s, 500);
        QCOMPARE(watchedRow(episode(), ahead, std::nullopt, 100).updatedAt, qint64(501));
        QCOMPARE(unwatchedRow(episode(), ahead, 100).updatedAt, qint64(501));
    }

    void displayFieldsAreNeverBlanked() {
        WatchState existing = row(u"tt1:1:3"_s, 1);
        existing.name = u"Old name"_s;
        existing.poster = u"https://img/old.jpg"_s;
        const WatchMarkTarget bare{u"tt1:1:3"_s, u"series:tt1"_s, {}, std::nullopt};
        const WatchState marked = unwatchedRow(bare, existing, 100);
        QCOMPARE(marked.name, std::optional(u"Old name"_s));
        QCOMPARE(marked.poster, std::optional(u"https://img/old.jpg"_s));
        QVERIFY(!unwatchedRow(bare, std::nullopt, 100).name.has_value());
    }

    void markingUnwatchedRecordsNoViewingAtAll() {
        const WatchState marked =
            unwatchedRow(episode(), row(u"tt1:1:3"_s, 1, 600, 3000, true), 100);
        QCOMPARE(marked.positionSec, 0.0);
        QCOMPARE(marked.durationSec, 0.0);
        QVERIFY(!marked.watched);
        QVERIFY(!hasWatchProgress(marked));
        QVERIFY(hasWatchProgress(row(u"x"_s, 1)));
        QVERIFY(hasWatchProgress(row(u"x"_s, 1, 0, 3000, true)));
    }

    void earlierEpisodesRunThroughEveryEarlierSeasonAndSkipSpecials() {
        const QList<QJsonObject> videos{ep(2, 2), ep(0, 1), ep(1, 2), ep(2, 1),
                                        ep(1, 1), ep(2, 3), ep(3, 1)};
        QCOMPARE(ids(earlierEpisodes(videos, ep(2, 3))),
                 (QStringList{u"tt1:1:1"_s, u"tt1:1:2"_s, u"tt1:2:1"_s, u"tt1:2:2"_s}));
        QVERIFY(earlierEpisodes(videos, ep(1, 1)).isEmpty());
    }

    void beforeASpecialOnlyEarlierSpecialsCount() {
        const QList<QJsonObject> videos{ep(0, 1), ep(0, 2), ep(1, 1), ep(std::nullopt, 3),
                                        ep(1, std::nullopt)};
        QCOMPARE(ids(earlierEpisodes(videos, ep(0, 3))), (QStringList{u"tt1:0:1"_s, u"tt1:0:2"_s}));
        QCOMPARE(ids(earlierEpisodes(videos, ep(std::nullopt, 3))),
                 (QStringList{u"tt1:0:1"_s, u"tt1:0:2"_s}));
        QVERIFY(earlierEpisodes(videos, ep(1, std::nullopt)).isEmpty());
    }

    void aBatchOfMarksIsStampedInOrder() {
        QList<WatchMarkTarget> targets;
        for (const QString& id : {u"tt1:1:1"_s, u"tt1:1:2"_s, u"tt1:1:3"_s}) {
            WatchMarkTarget target = episode();
            target.videoId = id;
            targets.append(target);
        }
        const QHash<QString, WatchState> existing{{u"tt1:1:2"_s, row(u"tt1:1:2"_s, 500)}};
        const QList<WatchState> rows = watchedRowsInOrder(targets, existing, 2880.0, 100);
        QCOMPARE(rows.at(0).updatedAt, qint64(100));
        QCOMPARE(rows.at(1).updatedAt, qint64(501));
        QCOMPARE(rows.at(2).updatedAt, qint64(502));
        QCOMPARE(rows.at(1).durationSec, 3000.0);
        QCOMPARE(rows.at(0).durationSec, 2880.0);
    }
};

QTEST_MAIN(WatchMarksTest)
#include "tst_watch_marks.moc"
