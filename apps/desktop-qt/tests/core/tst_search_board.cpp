#include "rules/SearchResults.h"
#include "search/SearchBoard.h"
#include "vectors.h"

#include <QJsonArray>
#include <QTest>

#include <algorithm>
#include <random>

using namespace halo::core;
using Qt::Literals::StringLiterals::operator""_s;

// Held to `packages/core/test/vectors/search-board.json`, which the
// TypeScript tests read too.

namespace {

QJsonObject vectors() {
    static const QJsonObject loaded = halo::testing::loadVectors(u"search-board.json"_s);
    return loaded;
}

QStringList stringList(const QJsonValue& value) {
    QStringList list;
    for (const QJsonValue& item : value.toArray()) {
        list.append(item.toString());
    }
    return list;
}

SearchAnswer answerOf(const QJsonObject& row) {
    SearchAnswer answer;
    const QString target = row.value(u"target"_s).toString();
    answer.target = BoardTarget{target,      target,     target, row.value(u"type"_s).toString(),
                                u"search"_s, u"Search"_s};
    answer.addonRank = row.value(u"addonRank"_s).toInt();
    for (const QJsonValue& title : row.value(u"titles"_s).toArray()) {
        answer.titles.append(title.toObject());
    }
    return answer;
}

QList<SearchAnswer> answersOf(const QJsonValue& rows) {
    QList<SearchAnswer> answers;
    for (const QJsonValue& row : rows.toArray()) {
        answers.append(answerOf(row.toObject()));
    }
    return answers;
}

SearchQueryParts parts(const QString& query) {
    return parseSearchQuery(query, vectors().value(u"currentYear"_s).toInt());
}

SearchQueryMeaning meaningOf(const QJsonValue& value) {
    return value.toString() == u"person"_s ? SearchQueryMeaning::Person : SearchQueryMeaning::Title;
}

QStringList idsOf(const QList<SearchTitle>& titles) {
    QStringList ids;
    for (const SearchTitle& title : titles) {
        ids.append(title.value(u"id"_s).toString());
    }
    return ids;
}

QStringList keysOf(const QList<RankedTitle>& ranked) {
    QStringList keys;
    for (const RankedTitle& entry : ranked) {
        keys.append(metaKey(entry.title));
    }
    return keys;
}

}  // namespace

class SearchBoardTest : public QObject {
    Q_OBJECT

private slots:
    void accentsFoldAway() {
        const QJsonArray rows = vectors().value(u"foldedText"_s).toArray();
        QVERIFY(!rows.isEmpty());
        for (const QJsonValue& row : rows) {
            const QJsonObject entry = row.toObject();
            QCOMPARE(foldedText(entry.value(u"text"_s).toString()),
                     entry.value(u"folded"_s).toString());
        }
    }

    void nameRelevanceTiers() {
        for (const QJsonValue& row : vectors().value(u"nameRelevance"_s).toArray()) {
            const QJsonObject entry = row.toObject();
            QCOMPARE(nameRelevance(entry.value(u"name"_s).toString(),
                                   entry.value(u"query"_s).toString()),
                     entry.value(u"tier"_s).toInt());
        }
    }

    void aTrailingYearIsReadApart() {
        for (const QJsonValue& row : vectors().value(u"parseQuery"_s).toArray()) {
            const QJsonObject entry = row.toObject();
            const SearchQueryParts got = parts(entry.value(u"query"_s).toString());
            QCOMPARE(got.full, entry.value(u"full"_s).toString());
            QCOMPARE(got.name, entry.value(u"name"_s).toString());
            const QJsonValue year = entry.value(u"year"_s);
            QCOMPARE(got.year,
                     year.isNull() ? std::optional<int>() : std::optional<int>(year.toInt()));
        }
    }

    void whatCountsAsNoPoster() {
        for (const QJsonValue& row : vectors().value(u"hasNoPoster"_s).toArray()) {
            const QJsonObject entry = row.toObject();
            QJsonObject meta;
            if (entry.contains(u"poster"_s)) {
                meta.insert(u"poster"_s, entry.value(u"poster"_s));
            }
            if (entry.contains(u"id"_s)) {
                meta.insert(u"id"_s, entry.value(u"id"_s));
            }
            QCOMPARE(hasNoPoster(meta), entry.value(u"none"_s).toBool());
        }
    }

    void rankingForAReveal() {
        for (const QJsonValue& rowValue : vectors().value(u"rank"_s).toArray()) {
            const QJsonObject row = rowValue.toObject();
            const QString label = row.value(u"case"_s).toString();
            const QList<SearchAnswer> answers = answersOf(row.value(u"answers"_s));
            const QList<RankedTitle> ranked =
                rankForReveal(answers, parts(row.value(u"query"_s).toString()));
            QStringList keys = keysOf(ranked);
            if (row.value(u"sorted"_s).toBool()) {
                keys.sort();
            }
            QVERIFY2(keys == stringList(row.value(u"keys"_s)), qPrintable(label));
            QVERIFY2(!ranked.isEmpty(), qPrintable(label));
            const QJsonObject first = row.value(u"first"_s).toObject();
            for (auto it = first.begin(); it != first.end(); ++it) {
                QVERIFY2(ranked.first().title.value(it.key()) == it.value(),
                         qPrintable(label + u": "_s + it.key()));
            }
            if (row.contains(u"firstTier"_s)) {
                QVERIFY2(ranked.first().tier == row.value(u"firstTier"_s).toInt(),
                         qPrintable(label));
            }
            if (row.contains(u"firstRank"_s)) {
                const QJsonObject expected = row.value(u"firstRank"_s).toObject();
                QCOMPARE(ranked.first().copies, expected.value(u"copies"_s).toInt());
                QCOMPARE(ranked.first().bestPosition, expected.value(u"bestPosition"_s).toInt());
                QCOMPARE(ranked.first().addonRank, expected.value(u"addonRank"_s).toInt());
            }
            if (row.value(u"reversedToo"_s).toBool()) {
                QList<SearchAnswer> reversed = answers;
                std::ranges::reverse(reversed);
                QCOMPARE(keysOf(rankForReveal(reversed, parts(row.value(u"query"_s).toString()))),
                         keysOf(ranked));
            }
        }
    }

    void byRelevanceKeepsEachLevelInOrder() {
        for (const QJsonValue& rowValue : vectors().value(u"byRelevance"_s).toArray()) {
            const QJsonObject row = rowValue.toObject();
            const QJsonArray sorted =
                byRelevance(row.value(u"titles"_s).toArray(), row.value(u"query"_s).toString());
            QStringList ids;
            for (const QJsonValue& title : sorted) {
                ids.append(title.toObject().value(u"id"_s).toString());
            }
            QCOMPARE(ids, stringList(row.value(u"ids"_s)));
        }
    }

    void oneCatalogJudgedByTheCutoffs() {
        for (const QJsonValue& rowValue : vectors().value(u"refine"_s).toArray()) {
            const QJsonObject row = rowValue.toObject();
            const QString label = row.value(u"case"_s).toString();
            QJsonObject answerRow{{u"target"_s, u"t/movie"_s},
                                  {u"type"_s, u"movie"_s},
                                  {u"addonRank"_s, 0},
                                  {u"titles"_s, row.value(u"titles"_s)}};
            const QList<RankedTitle> ranked =
                rankForReveal({answerOf(answerRow)}, parts(row.value(u"query"_s).toString()));
            const RevealCutoffs cutoffs = computeCutoffs(ranked);
            QStringList kept;
            for (const RankedTitle& entry : ranked) {
                if (passesCutoffs(entry, cutoffs)) {
                    kept.append(entry.title.value(u"id"_s).toString());
                }
            }
            if (row.contains(u"ids"_s)) {
                QVERIFY2(kept == stringList(row.value(u"ids"_s)), qPrintable(label));
            }
            if (row.contains(u"count"_s)) {
                QVERIFY2(kept.size() == row.value(u"count"_s).toInt(), qPrintable(label));
            }
            for (const QString& absent : stringList(row.value(u"absent"_s))) {
                QVERIFY2(!kept.contains(absent), qPrintable(label + u": "_s + absent));
            }
            if (row.contains(u"lastId"_s)) {
                QVERIFY2(!kept.isEmpty() && kept.last() == row.value(u"lastId"_s).toString(),
                         qPrintable(label));
            }
        }
    }

    void theBoardRevealsOnceAndLateAnswersOnlyFillInOrAppend() {
        for (const QJsonValue& rowValue : vectors().value(u"board"_s).toArray()) {
            const QJsonObject row = rowValue.toObject();
            const QString label = row.value(u"case"_s).toString();
            SearchBoard board;
            const RevealedSet revealed = board.reveal(answersOf(row.value(u"answers"_s)),
                                                      parts(row.value(u"query"_s).toString()),
                                                      meaningOf(row.value(u"meaning"_s)));
            if (row.contains(u"top"_s)) {
                const QJsonValue top = row.value(u"top"_s);
                const QString got = revealed.topMatch.has_value()
                                        ? revealed.topMatch->value(u"id"_s).toString()
                                        : QString();
                QVERIFY2(top.isNull() ? !revealed.topMatch.has_value() : got == top.toString(),
                         qPrintable(label + u": top"_s));
            }
            if (row.contains(u"titles"_s)) {
                QVERIFY2(idsOf(revealed.titles) == stringList(row.value(u"titles"_s)),
                         qPrintable(label + u": titles"_s));
            }
            const QJsonObject cutoffs = row.value(u"cutoffs"_s).toObject();
            const QHash<QString, bool> actual{{u"dropUnrelated"_s, revealed.cutoffs.dropUnrelated},
                                              {u"dropSomeWords"_s, revealed.cutoffs.dropSomeWords},
                                              {u"dropArtless"_s, revealed.cutoffs.dropArtless},
                                              {u"keepCredited"_s, revealed.cutoffs.keepCredited}};
            for (auto it = cutoffs.begin(); it != cutoffs.end(); ++it) {
                QVERIFY2(actual.value(it.key()) == it.value().toBool(),
                         qPrintable(label + u": "_s + it.key()));
            }
            int stepNumber = 0;
            for (const QJsonValue& stepValue : row.value(u"steps"_s).toArray()) {
                const QJsonObject step = stepValue.toObject();
                const QString where = u"%1: step %2"_s.arg(label).arg(stepNumber++);
                if (step.contains(u"admitPersonWork"_s)) {
                    QVERIFY2(board.admitPersonWork() == step.value(u"admitPersonWork"_s).toBool(),
                             qPrintable(where));
                    continue;
                }
                const BoardDiff diff = board.absorb(answerOf(step.value(u"absorb"_s).toObject()));
                if (step.contains(u"appends"_s)) {
                    QVERIFY2(idsOf(diff.appends) == stringList(step.value(u"appends"_s)),
                             qPrintable(where + u": appends"_s));
                }
                if (step.contains(u"updates"_s)) {
                    const QJsonArray updates = step.value(u"updates"_s).toArray();
                    QVERIFY2(diff.updates.size() == updates.size(),
                             qPrintable(where + u": updates"_s));
                    for (int at = 0; at < updates.size(); ++at) {
                        const QJsonObject expected = updates.at(at).toObject();
                        const BoardDiff::Update& got = diff.updates.at(at);
                        QVERIFY2(got.index == expected.value(u"index"_s).toInt(),
                                 qPrintable(where));
                        for (auto it = expected.begin(); it != expected.end(); ++it) {
                            if (it.key() != u"index"_s) {
                                QVERIFY2(got.title.value(it.key()) == it.value(),
                                         qPrintable(where + u": "_s + it.key()));
                            }
                        }
                        QVERIFY2(board.titles().at(got.index) == got.title,
                                 qPrintable(where + u": kept on the board"_s));
                    }
                }
                if (step.contains(u"topMatchUpdate"_s)) {
                    const QJsonValue expected = step.value(u"topMatchUpdate"_s);
                    if (expected.isNull()) {
                        QVERIFY2(!diff.topMatchUpdate.has_value(),
                                 qPrintable(where + u": top match"_s));
                    } else {
                        QVERIFY2(diff.topMatchUpdate.has_value(),
                                 qPrintable(where + u": top match"_s));
                        const QJsonObject fields = expected.toObject();
                        for (auto it = fields.begin(); it != fields.end(); ++it) {
                            QVERIFY2(diff.topMatchUpdate->value(it.key()) == it.value(),
                                     qPrintable(where + u": top "_s + it.key()));
                        }
                    }
                }
            }
            if (row.contains(u"finalTitles"_s)) {
                QVERIFY2(idsOf(board.titles()) == stringList(row.value(u"finalTitles"_s)),
                         qPrintable(label + u": final"_s));
            }
            if (row.contains(u"finalTop"_s)) {
                QVERIFY2(
                    board.topMatch().has_value() && board.topMatch()->value(u"id"_s).toString() ==
                                                        row.value(u"finalTop"_s).toString(),
                    qPrintable(label + u": final top"_s));
            }
        }
    }

    void posterLinksWorthCheckingBeforeTheReveal() {
        for (const QJsonValue& rowValue : vectors().value(u"posterLinks"_s).toArray()) {
            const QJsonObject row = rowValue.toObject();
            const QList<SearchAnswer> answers = answersOf(row.value(u"answers"_s));
            const SearchQueryParts query = parts(row.value(u"query"_s).toString());
            const SearchQueryMeaning meaning = meaningOf(row.value(u"meaning"_s));
            QCOMPARE(revealPosterLinks(answers, query, meaning, row.value(u"limit"_s).toInt()),
                     stringList(row.value(u"links"_s)));
            QVERIFY(revealPosterLinks(answers, query, meaning, 2).size() <= 2);
        }
    }

    void mergingCopiesAndTheMissingPosterMark() {
        for (const QJsonValue& rowValue : vectors().value(u"mergeCopies"_s).toArray()) {
            const QJsonObject row = rowValue.toObject();
            const QJsonObject merged =
                mergeCopies(row.value(u"kept"_s).toObject(), row.value(u"other"_s).toObject());
            QCOMPARE(merged.value(u"posterMissing"_s).toBool(),
                     row.value(u"posterMissing"_s).toBool());
            if (row.contains(u"poster"_s)) {
                QCOMPARE(merged.value(u"poster"_s).toString(), row.value(u"poster"_s).toString());
            }
        }
    }

    void whenResultsAreRevealed() {
        for (const QJsonValue& rowValue : vectors().value(u"reveal"_s).toArray()) {
            const QJsonObject row = rowValue.toObject();
            const RevealDecision want = row.value(u"decision"_s).toString() == u"reveal"_s
                                            ? RevealDecision::Reveal
                                            : RevealDecision::Wait;
            QVERIFY(decideReveal(row.value(u"pending"_s).toInt(), row.value(u"total"_s).toInt(),
                                 row.value(u"answeredWithItems"_s).toInt(),
                                 row.value(u"sinceMs"_s).toInt()) == want);
        }
    }

    void suggestionsAndNotes() {
        for (const QJsonValue& rowValue : vectors().value(u"suggestions"_s).toArray()) {
            const QJsonObject row = rowValue.toObject();
            QCOMPARE(searchSuggestions(stringList(row.value(u"history"_s)),
                                       row.value(u"typed"_s).toString(),
                                       stringList(row.value(u"found"_s))),
                     stringList(row.value(u"expect"_s)));
        }
        for (const QJsonValue& rowValue : vectors().value(u"failureNote"_s).toArray()) {
            const QJsonObject row = rowValue.toObject();
            QCOMPARE(searchFailureNote(stringList(row.value(u"failed"_s)),
                                       row.value(u"total"_s).toInt()),
                     row.value(u"note"_s).toString());
        }
        for (const QJsonValue& rowValue : vectors().value(u"stillAsking"_s).toArray()) {
            const QJsonObject row = rowValue.toObject();
            QCOMPARE(searchStillAskingNote(row.value(u"pending"_s).toInt()),
                     row.value(u"note"_s).toString());
        }
    }

    void anUnrevealedBoardAbsorbsNothing() {
        SearchBoard board;
        SearchAnswer answer;
        answer.titles.append(
            QJsonObject{{u"id"_s, u"tt1"_s}, {u"type"_s, u"movie"_s}, {u"name"_s, u"Dune"_s}});
        QVERIFY(board.absorb(answer).isEmpty());
        QVERIFY(board.titles().isEmpty());
        QVERIFY(!board.admitPersonWork());
    }

    void queryLimits() {
        QCOMPARE(cappedQuery(QString(130, u'a')).size(), qsizetype(120));
        QCOMPARE(cappedQuery(QString(119, u'a') + QString::fromUcs4(U"\U0001F600")).size(),
                 qsizetype(119));
        QVERIFY(!isSearchableQuery(u" a "_s));
        QVERIFY(isSearchableQuery(u" ab "_s));
    }

    void searchTargetsAreFilmAndSeriesCatalogsThatNeedOnlyTheQuery() {
        const auto searchExtra = QJsonArray{QJsonObject{{u"name"_s, u"search"_s}}};
        const QJsonObject manifest{
            {u"name"_s, u"A"_s},
            {u"catalogs"_s,
             QJsonArray{
                 QJsonObject{
                     {u"type"_s, u"movie"_s}, {u"id"_s, u"top"_s}, {u"extra"_s, searchExtra}},
                 QJsonObject{{u"type"_s, u"series"_s},
                             {u"id"_s, u"legacy"_s},
                             {u"extraSupported"_s, QJsonArray{u"search"_s}}},
                 QJsonObject{{u"type"_s, u"movie"_s},
                             {u"id"_s, u"genre"_s},
                             {u"extra"_s, QJsonArray{QJsonObject{{u"name"_s, u"search"_s}},
                                                     QJsonObject{{u"name"_s, u"genre"_s},
                                                                 {u"isRequired"_s, true}}}}},
                 QJsonObject{
                     {u"type"_s, u"tv"_s}, {u"id"_s, u"channels"_s}, {u"extra"_s, searchExtra}},
                 QJsonObject{
                     {u"type"_s, u"other"_s}, {u"id"_s, u"torrents"_s}, {u"extra"_s, searchExtra}},
                 QJsonObject{{u"type"_s, u"movie"_s}, {u"id"_s, u"browse"_s}}}}};
        const QList<BoardTarget> targets =
            searchTargets(QJsonArray{QJsonObject{{u"id"_s, u"a"_s}, {u"manifest"_s, manifest}}});
        QStringList keys;
        for (const BoardTarget& target : targets) {
            keys.append(target.key);
        }
        QCOMPARE(keys, (QStringList{u"a/movie/top"_s, u"a/series/legacy"_s}));
    }

    void whateverTheArrivalOrderALateAnswerNeverMovesRemovesOrReplacesACard() {
        const auto full = [](const QString& id, const QString& name, QJsonObject extra = {}) {
            QJsonObject title{
                {u"id"_s, id},
                {u"type"_s, u"movie"_s},
                {u"name"_s, name},
                {u"releaseInfo"_s, u"2016"_s},
                {u"poster"_s, u"https://image.tmdb.org/t/p/w500/"_s + id + u".jpg"_s}};
            for (auto it = extra.begin(); it != extra.end(); ++it) {
                title.insert(it.key(), it.value());
            }
            return title;
        };
        const auto answer = [](const QString& target, const QString& type, int rank,
                               QList<QJsonObject> titles) {
            SearchAnswer built;
            built.target = BoardTarget{target, target, target, type, u"search"_s, u"Search"_s};
            built.addonRank = rank;
            built.titles = std::move(titles);
            return built;
        };
        const QList<SearchAnswer> answers{
            answer(u"c/movie"_s, u"movie"_s, 0,
                   {full(u"tt1160419"_s, u"Dune"_s, {{u"releaseInfo"_s, u"2021"_s}}),
                    full(u"tt15239678"_s, u"Dune: Part Two"_s),
                    full(u"tt0087182"_s, u"Dune"_s, {{u"releaseInfo"_s, u"1984"_s}})}),
            answer(u"c/series"_s, u"series"_s, 0,
                   {QJsonObject{{u"id"_s, u"tt10466872"_s},
                                {u"type"_s, u"series"_s},
                                {u"name"_s, u"Dune: Prophecy"_s},
                                {u"releaseInfo"_s, u"2024"_s}},
                    QJsonObject{{u"id"_s, u"tt0142032"_s},
                                {u"type"_s, u"series"_s},
                                {u"name"_s, u"Dune"_s},
                                {u"releaseInfo"_s, u"2000"_s}}}),
            answer(u"t/movie"_s, u"movie"_s, 1,
                   {full(u"tmdb:438631"_s, u"Dune"_s,
                         {{u"releaseInfo"_s, u"2021"_s},
                          {u"imdb_id"_s, u"tt1160419"_s},
                          {u"imdbRating"_s, u"7.8"_s}}),
                    full(u"tmdb:693134"_s, u"Dune: Part Two"_s, {{u"imdb_id"_s, u"tt15239678"_s}}),
                    full(u"tmdb:1"_s, u"Dune Drifter"_s)}),
            answer(
                u"m/movie"_s, u"movie"_s, 2,
                {QJsonObject{{u"id"_s, u"mf1706190"_s},
                             {u"type"_s, u"movie"_s},
                             {u"name"_s, u"Dune (2021)"_s}},
                 QJsonObject{
                     {u"id"_s, u"mf17"_s}, {u"type"_s, u"movie"_s}, {u"name"_s, u"Dune World"_s}},
                 full(u"tmdb:2"_s, u"Faust and the Devil"_s)}),
            answer(u"o/movie"_s, u"movie"_s, 3,
                   {QJsonObject{{u"id"_s, u"tt0087182"_s},
                                {u"type"_s, u"movie"_s},
                                {u"name"_s, u"Dune"_s},
                                {u"releaseInfo"_s, u"1984"_s},
                                {u"imdbRating"_s, u"6.3"_s}},
                    full(u"o:3"_s, u"Dune Messiah"_s), full(u"o:4"_s, u"Children of Dune"_s)})};
        for (unsigned seed = 1; seed <= 40; ++seed) {
            std::mt19937 random(seed);
            QList<SearchAnswer> order = answers;
            std::ranges::shuffle(order, random);
            const int revealedCount =
                static_cast<int>(seed % static_cast<unsigned>(order.size())) + 1;
            for (const QString& query : {u"dune"_s, u"dune 2021"_s}) {
                SearchBoard board;
                const RevealedSet revealed =
                    board.reveal(order.mid(0, revealedCount), parts(query));
                QStringList shown;
                for (const SearchTitle& title : revealed.titles) {
                    shown.append(metaKey(title));
                }
                const QString top =
                    revealed.topMatch.has_value() ? metaKey(*revealed.topMatch) : QString();
                for (const SearchAnswer& late : order.mid(revealedCount)) {
                    const qsizetype before = board.titles().size();
                    const BoardDiff diff = board.absorb(late);
                    QStringList now;
                    for (const SearchTitle& title : board.titles()) {
                        now.append(metaKey(title));
                    }
                    QVERIFY2(now.size() == before + diff.appends.size(),
                             qPrintable(u"seed %1"_s.arg(seed)));
                    QVERIFY2(now.mid(0, shown.size()) == shown, qPrintable(u"seed %1"_s.arg(seed)));
                    for (const BoardDiff::Update& update : diff.updates) {
                        QVERIFY2(update.index < before, qPrintable(u"seed %1"_s.arg(seed)));
                        QVERIFY2(metaKey(update.title) == now.at(update.index),
                                 qPrintable(u"seed %1"_s.arg(seed)));
                    }
                    const QString topNow =
                        board.topMatch().has_value() ? metaKey(*board.topMatch()) : QString();
                    QVERIFY2(topNow == top, qPrintable(u"seed %1"_s.arg(seed)));
                    shown = now;
                }
            }
        }
    }
};

QTEST_MAIN(SearchBoardTest)
#include "tst_search_board.moc"
