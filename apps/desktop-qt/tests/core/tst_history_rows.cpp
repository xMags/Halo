#include "history/HistoryRows.h"

#include <QLocale>
#include <QTest>

using namespace halo::core;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

WatchState row(const QString& itemId, const QString& videoId, qint64 updatedAt,
               std::optional<QString> name = u"Title"_s, bool watched = false,
               double position = 600.0, double duration = 3000.0) {
    WatchState state;
    state.itemId = itemId;
    state.videoId = videoId;
    state.updatedAt = updatedAt;
    state.name = std::move(name);
    state.watched = watched;
    state.positionSec = position;
    state.durationSec = duration;
    return state;
}

QStringList videoIds(const QList<HistoryEntry>& entries) {
    QStringList ids;
    for (const HistoryEntry& entry : entries) {
        ids << entry.videoId;
    }
    return ids;
}

qint64 at(int year, int month, int day, int hour = 12) {
    return QDateTime(QDate(year, month, day), QTime(hour, 0)).toMSecsSinceEpoch();
}

}  // namespace

class HistoryRowsTest : public QObject {
    Q_OBJECT

private slots:
    void everyPlayedVideoIsItsOwnRowNewestFirst() {
        const auto history = buildHistory({row(u"series:a"_s, u"a:1:1"_s, 10, u"Show"_s, true),
                                           row(u"series:a"_s, u"a:1:2"_s, 30, u"Show"_s),
                                           row(u"movie:b"_s, u"b"_s, 20, u"Film"_s, false, 2990.0)},
                                          {}, HomeFilter::All);
        QCOMPARE(videoIds(history), (QStringList{u"a:1:2"_s, u"b"_s, u"a:1:1"_s}));
        QCOMPARE(history.at(0).metaId, u"a"_s);
        QVERIFY(!history.at(0).finished);
        QVERIFY(history.at(1).finished);
        QVERIFY(history.at(2).finished);
    }

    void theFilterAppliesAndAnythingNotASeriesIsAMovie() {
        const QList<WatchState> states{row(u"series:a"_s, u"a:1:1"_s, 3),
                                       row(u"movie:b"_s, u"b"_s, 2),
                                       row(u"anime:kitsu:1"_s, u"kitsu:1:1"_s, 1)};
        QCOMPARE(videoIds(buildHistory(states, {}, HomeFilter::Movie)),
                 (QStringList{u"b"_s, u"kitsu:1:1"_s}));
        QCOMPARE(videoIds(buildHistory(states, {}, HomeFilter::Series)), (QStringList{u"a:1:1"_s}));
    }

    void theLibraryOnlyLendsANameAndUnnamedRowsAreLeftOut() {
        LibraryItem saved;
        saved.id = u"movie:b"_s;
        saved.type = u"movie"_s;
        saved.name = u"Saved name"_s;
        saved.poster = u"https://p.test/b.jpg"_s;
        const auto history = buildHistory({row(u"movie:b"_s, u"b"_s, 2, std::nullopt),
                                           row(u"movie:c"_s, u"c"_s, 1, std::nullopt)},
                                          {saved}, HomeFilter::All);
        QCOMPARE(history.size(), 1);
        QCOMPARE(history.at(0).name, u"Saved name"_s);
        QCOMPARE(history.at(0).poster, std::optional<QString>(u"https://p.test/b.jpg"_s));
    }

    void removedRowsDoNotShow() {
        WatchState gone = row(u"movie:a"_s, u"a"_s, 5);
        gone.removedAt = 5;
        QVERIFY(buildHistory({gone}, {}, HomeFilter::All).isEmpty());
    }

    void rowsGroupByTheLocalCalendar() {
        const QDateTime now(QDate(2026, 10, 29), QTime(15, 0));
        QList<HistoryEntry> entries;
        for (const qint64 when :
             {at(2026, 10, 29), at(2026, 10, 29), at(2026, 10, 28), at(2026, 10, 24),
              at(2026, 10, 20), at(2026, 10, 2), at(2026, 9, 30)}) {
            HistoryEntry entry;
            entry.videoId = QString::number(entries.size());
            entry.name = u"x"_s;
            entry.updatedAt = when;
            entries.append(entry);
        }
        const auto groups = groupHistory(entries, now);
        const QLocale locale;
        QCOMPARE(groups.size(), 5);
        QCOMPARE(groups.at(0).label, u"Today"_s);
        QCOMPARE(groups.at(0).entries.size(), 2);
        QCOMPARE(groups.at(1).label, u"Yesterday"_s);
        QCOMPARE(groups.at(2).label, u"Earlier this week"_s);
        QCOMPARE(groups.at(3).label, locale.toString(QDate(2026, 10, 2), u"MMMM yyyy"_s));
        QCOMPARE(groups.at(3).entries.size(), 2);
        QCOMPARE(groups.at(4).label, locale.toString(QDate(2026, 9, 30), u"MMMM yyyy"_s));
    }

    void searchKeepsTitlesHoldingEveryWordIgnoringCaseAndAccents() {
        const auto history =
            buildHistory({row(u"movie:a"_s, u"a"_s, 3, u"Spider-Man: Across the Spider-Verse"_s),
                          row(u"movie:b"_s, u"b"_s, 2, u"Amélie"_s),
                          row(u"movie:c"_s, u"c"_s, 1, u"Spider Baby"_s)},
                         {}, HomeFilter::All);
        QCOMPARE(videoIds(searchHistory(history, u"spider verse"_s)), (QStringList{u"a"_s}));
        QCOMPARE(videoIds(searchHistory(history, u"AMELIE"_s)), (QStringList{u"b"_s}));
        QCOMPARE(searchHistory(history, u"   "_s).size(), 3);
    }

    void inProgressHoldsWhatIsNotFinishedAndTabsCountWhatTheyShow() {
        const auto history = buildHistory(
            {row(u"series:a"_s, u"a:1:1"_s, 10, u"T"_s, true), row(u"series:a"_s, u"a:1:2"_s, 30),
             row(u"movie:b"_s, u"b"_s, 20), row(u"movie:c"_s, u"c"_s, 5, u"T"_s, true)},
            {}, HomeFilter::All);
        QCOMPARE(videoIds(filterHistoryView(history, HistoryView::InProgress)),
                 (QStringList{u"a:1:2"_s, u"b"_s}));
        QCOMPARE(countHistoryViews(history), (HistoryCounts{4, 2, 2, 2}));
    }

    void aRowSaysWatchedWhatIsLeftOrOnlyThatItStarted() {
        const auto history = buildHistory({row(u"movie:a"_s, u"a"_s, 30, u"T"_s, false, 600, 3000),
                                           row(u"movie:b"_s, u"b"_s, 20, u"T"_s, true),
                                           row(u"movie:c"_s, u"c"_s, 10, u"T"_s, false, 40, 0)},
                                          {}, HomeFilter::All);
        QCOMPARE(historyStateText(history.at(0)), u"40 min left"_s);
        QCOMPARE(historyStateText(history.at(1)), u"Watched"_s);
        QCOMPARE(historyStateText(history.at(2)), u"Started"_s);
        QCOMPARE(historyProgress(history.at(0)), 0.2);
        QCOMPARE(historyProgress(history.at(1)), 0.0);
        QCOMPARE(historyProgress(history.at(2)), 0.0);
        QCOMPARE(historyTitleCount(1), u"1 title"_s);
        QCOMPARE(historyTitleCount(3), u"3 titles"_s);
    }

    void timeLeftReadsLikeTheOtherClients() {
        QCOMPARE(formatTimeLeft(0, 30), u"under a min left"_s);
        QCOMPARE(formatTimeLeft(0, 18 * 60), u"18 min left"_s);
        QCOMPARE(formatTimeLeft(0, 120 * 60), u"2 h left"_s);
        QCOMPARE(formatTimeLeft(0, 135 * 60), u"2 h 15 min left"_s);
        QCOMPARE(formatTimeLeft(500, 100), u"under a min left"_s);
    }

    void theNoteCoversLoadingEmptySearchAndEmptyTabs() {
        HistoryNoteInput base;
        base.hasAny = true;
        base.groupsEmpty = true;
        auto with = [&](auto change) {
            HistoryNoteInput input = base;
            change(input);
            return historyNote(input);
        };
        QCOMPARE(with([](auto& i) { i.loading = true; }),
                 std::optional(u"Loading your history…"_s));
        QVERIFY(!with([](auto& i) { i.failed = true; }).has_value());
        QCOMPARE(with([](auto& i) { i.hasAny = false; }),
                 std::optional(u"Nothing watched yet. What you play shows up here."_s));
        QVERIFY(!with([](auto& i) { i.groupsEmpty = false; }).has_value());
        QCOMPARE(with([](auto& i) { i.query = u" dune "_s; }),
                 std::optional(u"Nothing in your history matches “dune”."_s));
        QCOMPARE(with([](auto& i) { i.view = HistoryView::InProgress; }),
                 std::optional(u"Nothing in progress. Everything you started is finished."_s));
        QCOMPARE(with([](auto& i) { i.view = HistoryView::Movie; }),
                 std::optional(u"No movies in your history."_s));
        QCOMPARE(with([](auto& i) { i.view = HistoryView::Series; }),
                 std::optional(u"No series in your history."_s));
    }

    void removingRowsWritesTombstonesWithANewTime() {
        const auto rows = removedRows({row(u"movie:a"_s, u"a"_s, 5)}, 99);
        QCOMPARE(rows.at(0).removedAt, std::optional<qint64>(99));
        QCOMPARE(rows.at(0).updatedAt, qint64(99));
        QCOMPARE(rows.at(0).positionSec, 600.0);
    }
};

QTEST_MAIN(HistoryRowsTest)
#include "tst_history_rows.moc"
