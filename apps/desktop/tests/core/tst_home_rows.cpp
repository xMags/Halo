#include "browse/CatalogPaging.h"
#include "browse/HomeRows.h"
#include "sync/Repositories.h"

#include <QTest>

using namespace halo::core;
using Qt::Literals::StringLiterals::operator""_s;

// The cases of the retired Tauri client's tests/homeRows.test.ts, catalogLanguage.test.ts and
// catalogPaging.test.ts, for the C++ app.

namespace {

WatchState row(const QString& itemId, const QString& videoId, qint64 updatedAt = 1,
               double positionSec = 600, std::optional<QString> name = u"Title"_s,
               bool watched = false) {
    WatchState state;
    state.itemId = itemId;
    state.videoId = videoId;
    state.positionSec = positionSec;
    state.durationSec = 3000;
    state.watched = watched;
    state.updatedAt = updatedAt;
    state.name = std::move(name);
    return state;
}

NextEpisodeLookup unknown(const ContinueNextRequest&) {
    return {};
}

QStringList videosOf(const ContinueShelf& shelf) {
    QStringList ids;
    for (const ContinueCard& card : shelf.cards) {
        ids.append(card.videoId);
    }
    return ids;
}

QJsonObject meta(const QString& id, const QString& type = u"movie"_s) {
    return {{u"id"_s, id}, {u"type"_s, type}, {u"name"_s, id}};
}

QStringList idsOf(const QJsonArray& metas) {
    QStringList ids;
    for (const QJsonValue& value : metas) {
        ids.append(value.toObject().value(u"id"_s).toString());
    }
    return ids;
}

QJsonObject languageCatalog() {
    QJsonArray options;
    for (const QString& language : {u"English"_s, u"Hindi"_s, u"Tamil"_s, u"Telugu"_s, u"French"_s,
                                    u"German"_s, u"Japanese"_s, u"Korean"_s}) {
        options.append(language);
    }
    return {
        {u"extra"_s, QJsonArray{QJsonObject{{u"name"_s, u"genre"_s}, {u"options"_s, options}}}}};
}

}  // namespace

class HomeRowsTest : public QObject {
    Q_OBJECT

private slots:
    void itemIdsSplitOnTheFirstColonAndABareIdIsAFilm() {
        QCOMPARE(itemType(u"series:tt0903747"_s), u"series"_s);
        QCOMPARE(itemMetaId(u"series:tt0903747"_s), u"tt0903747"_s);
        QCOMPARE(itemMetaId(u"anime:kitsu:1376"_s), u"kitsu:1376"_s);
        QCOMPARE(itemType(u"tt0111161"_s), u"movie"_s);
        QCOMPARE(itemMetaId(u"tt0111161"_s), u"tt0111161"_s);
    }

    void newestActivityFirstOneCardPerShow() {
        const ContinueShelf shelf =
            buildContinueShelf({row(u"series:a"_s, u"a:1:1"_s, 10),
                                row(u"series:a"_s, u"a:1:2"_s, 30), row(u"movie:b"_s, u"b"_s, 20)},
                               {}, unknown);
        QCOMPARE(videosOf(shelf), (QStringList{u"a:1:2"_s, u"b"_s}));
        QCOMPARE(shelf.cards.at(0).itemId, u"series:a"_s);
    }

    void aBarelyStartedRowNeitherShowsNorSpeaksForItsShow() {
        const ContinueShelf shelf = buildContinueShelf(
            {row(u"series:a"_s, u"a:1:2"_s, 30, 30), row(u"series:a"_s, u"a:1:1"_s, 10, 900)}, {},
            unknown);
        QCOMPARE(videosOf(shelf), QStringList{u"a:1:1"_s});
    }

    void aFinishedFilmLeavesTheShelfAndHidesItsOlderPartialRows() {
        const ContinueShelf shelf = buildContinueShelf(
            {row(u"movie:b"_s, u"b"_s, 30, 2900), row(u"movie:b"_s, u"b"_s, 10, 600)}, {}, unknown);
        QCOMPARE(shelf.cards.size(), 0);
        QCOMPARE(shelf.requests.size(), 0);
    }

    void theWatchedFlagOrNinetyFivePercentFinishesARow() {
        QCOMPARE(buildContinueShelf({row(u"movie:b"_s, u"b"_s, 1, 60, u"T"_s, true)}, {}, unknown)
                     .cards.size(),
                 0);
        QCOMPARE(buildContinueShelf({row(u"movie:c"_s, u"c"_s, 1, 2850)}, {}, unknown).cards.size(),
                 0);
    }

    void aFinishedEpisodeAsksForItsSuccessorThenShowsItAsUpNext() {
        const QList<WatchState> rows{row(u"series:a"_s, u"a:1:3"_s, 5, 600, u"Title"_s, true)};
        const ContinueShelf asking = buildContinueShelf(rows, {}, unknown);
        QCOMPARE(asking.cards.size(), 0);
        QCOMPARE(asking.requests,
                 (QList<ContinueNextRequest>{{u"series:a"_s, u"series"_s, u"a"_s, u"a:1:3"_s}}));

        const ContinueShelf resolved = buildContinueShelf(rows, {}, [](const ContinueNextRequest&) {
            return NextEpisodeLookup{NextEpisodeLookup::State::Resolved, u"a:1:4"_s};
        });
        QCOMPARE(resolved.requests.size(), 0);
        QCOMPARE(resolved.cards.size(), 1);
        QCOMPARE(resolved.cards.at(0).kind, ContinueCard::Kind::Next);
        QCOMPARE(resolved.cards.at(0).videoId, u"a:1:4"_s);
        QCOMPARE(resolved.cards.at(0).positionSec, 0.0);
        QCOMPARE(resolved.cards.at(0).durationSec, 0.0);

        const ContinueShelf over = buildContinueShelf(rows, {}, [](const ContinueNextRequest&) {
            return NextEpisodeLookup{NextEpisodeLookup::State::None, {}};
        });
        QCOMPARE(over.cards.size(), 0);
        QCOMPARE(over.requests.size(), 0);
    }

    void theLibrarySuppliesAMissingNameAndPosterNoNameAtAllIsSkipped() {
        LibraryItem item;
        item.id = u"series:a"_s;
        item.type = u"series"_s;
        item.name = u"From Library"_s;
        item.poster = u"p.jpg"_s;
        const ContinueShelf shelf =
            buildContinueShelf({row(u"series:a"_s, u"a:1:1"_s, 20, 600, std::nullopt),
                                row(u"series:z"_s, u"z:1:1"_s, 30, 600, std::nullopt)},
                               {item}, unknown);
        QCOMPARE(shelf.cards.size(), 1);
        QCOMPARE(shelf.cards.at(0).itemId, u"series:a"_s);
        QCOMPARE(shelf.cards.at(0).name, u"From Library"_s);
        QCOMPARE(shelf.cards.at(0).poster, std::optional<QString>(u"p.jpg"_s));
    }

    void cardsAndRequestsAreCapped() {
        QList<WatchState> rows;
        for (int index = 0; index < 12; ++index) {
            rows.append(row(u"movie:m%1"_s.arg(index), u"m%1"_s.arg(index), 100 - index));
        }
        QCOMPARE(buildContinueShelf(rows, {}, unknown, 8, 8).cards.size(), 8);
        QList<WatchState> finished;
        for (int index = 0; index < 12; ++index) {
            finished.append(row(u"series:s%1"_s.arg(index), u"s%1:1:1"_s.arg(index), 100 - index,
                                600, u"T"_s, true));
        }
        QCOMPARE(buildContinueShelf(finished, {}, unknown, 8, 3).requests.size(), 3);
    }

    void featuredTakesBackdropsFirstInCatalogOrderWithoutRepeats() {
        QJsonArray candidates{
            QJsonObject{{u"id"_s, u"1"_s}, {u"type"_s, u"movie"_s}},
            QJsonObject{{u"id"_s, u"2"_s}, {u"type"_s, u"movie"_s}, {u"background"_s, u"b2"_s}},
            QJsonObject{{u"id"_s, u"3"_s}, {u"type"_s, u"series"_s}, {u"background"_s, u"b3"_s}},
            QJsonObject{{u"id"_s, u"2"_s}, {u"type"_s, u"movie"_s}, {u"background"_s, u"b2"_s}},
            QJsonObject{{u"id"_s, u"4"_s}, {u"type"_s, u"movie"_s}},
        };
        QCOMPARE(selectFeatured(HomeFilter::All, candidates, 5), (std::vector<int>{1, 2, 0, 4}));
        QCOMPARE(selectFeatured(HomeFilter::All, candidates, 2), (std::vector<int>{1, 2}));
    }

    void featuredHonoursTheFilterTreatingAnythingButASeriesAsAFilm() {
        QJsonArray candidates{
            QJsonObject{{u"id"_s, u"1"_s}, {u"type"_s, u"series"_s}, {u"background"_s, u"b"_s}},
            QJsonObject{{u"id"_s, u"2"_s}, {u"type"_s, u"movie"_s}, {u"background"_s, u"b"_s}},
            QJsonObject{{u"id"_s, u"3"_s}, {u"type"_s, u"tv"_s}, {u"background"_s, u"b"_s}},
        };
        QCOMPARE(selectFeatured(HomeFilter::Movie, candidates, 5), (std::vector<int>{1, 2}));
        QCOMPARE(selectFeatured(HomeFilter::Series, candidates, 5), (std::vector<int>{0}));
    }

    void homeShowsOnlyFilmAndSeriesCatalogs() {
        QVERIFY(isHomeCatalogType(u"movie"_s));
        QVERIFY(isHomeCatalogType(u"series"_s));
        QVERIFY(!isHomeCatalogType(u"other"_s));
        QVERIFY(!isHomeCatalogType(u"channel"_s));
        QVERIFY(!isHomeCatalogType(u"tv"_s));
    }

    void aShelfIsTitledByNameAndKindWithItsAddonBeside() {
        QCOMPARE(catalogShelfLabels(u"Popular"_s, u"movie"_s, u"Cinemeta"_s),
                 (ShelfLabels{u"Popular Movies"_s, u"CINEMETA"_s}));
        QCOMPARE(catalogShelfLabels(u"Featured"_s, u"series"_s, u" Cinemeta "_s),
                 (ShelfLabels{u"Featured Series"_s, u"CINEMETA"_s}));
    }

    void aNameThatAlreadySaysItsKindIsNotDoubled() {
        QCOMPARE(catalogShelfLabels(u"Trending Movies"_s, u"movie"_s, u"TMDB"_s).title,
                 u"Trending Movies"_s);
        QCOMPARE(catalogShelfLabels(u"Top Films"_s, u"movie"_s, u"TMDB"_s).title, u"Top Films"_s);
        QCOMPARE(catalogShelfLabels(u"Popular TV Shows"_s, u"series"_s, u"TMDB"_s).title,
                 u"Popular TV Shows"_s);
        QCOMPARE(catalogShelfLabels(u"Anime Series"_s, u"series"_s, u"Kitsu"_s).title,
                 u"Anime Series"_s);
        // "Showcase" holds "show" but does not say the catalog is of shows.
        QCOMPARE(catalogShelfLabels(u"Showcase"_s, u"series"_s, u"Addon"_s).title,
                 u"Showcase Series"_s);
    }

    void aCatalogWithNoNameIsTitledByItsKind() {
        QCOMPARE(catalogShelfLabels(std::nullopt, u"movie"_s, u"Addon"_s).title, u"Movies"_s);
        QCOMPARE(catalogShelfLabels(u"   "_s, u"series"_s, u"Addon"_s).title, u"Series"_s);
    }

    void anAddonsOwnPrefixMovesFromTheTitleToTheSourceLine() {
        QCOMPARE(catalogShelfLabels(u"TMDB - Latest Releases"_s, u"movie"_s,
                                    u"The Movie Database Addon"_s),
                 (ShelfLabels{u"Latest Movie Releases"_s, u"TMDB"_s}));
        QCOMPARE(catalogShelfLabels(u"TMDB: Popular"_s, u"series"_s, u"The Movie Database Addon"_s),
                 (ShelfLabels{u"Popular Series"_s, u"TMDB"_s}));
        QCOMPARE(catalogShelfLabels(u"Cinemeta - Popular"_s, u"movie"_s, u"Cinemeta"_s),
                 (ShelfLabels{u"Popular Movies"_s, u"CINEMETA"_s}));
    }

    void aPrefixThatIsNotTheAddonStaysInTheTitle() {
        QCOMPARE(catalogShelfLabels(u"Star Wars - Saga"_s, u"movie"_s, u"Collections"_s).title,
                 u"Star Wars - Saga Movies"_s);
        // No spaces around the hyphen: part of a word, not a separator.
        QCOMPARE(catalogShelfLabels(u"Spider-Man Picks"_s, u"movie"_s, u"Fan Lists"_s).title,
                 u"Spider-Man Movie Picks"_s);
    }

    void theSourceLineDropsATrailingAddon() {
        QCOMPARE(catalogShelfLabels(u"Popular"_s, u"movie"_s, u"The Movie Database Addon"_s).source,
                 u"THE MOVIE DATABASE"_s);
        QCOMPARE(
            catalogShelfLabels(u"Popular"_s, u"movie"_s, u"Streaming Catalogs Add-on"_s).source,
            u"STREAMING CATALOGS"_s);
    }

    void aNameEndingOnAPluralNounTakesTheKindInFrontOfIt() {
        QCOMPARE(catalogShelfLabels(u"Latest Releases"_s, u"movie"_s, u"Addon"_s).title,
                 u"Latest Movie Releases"_s);
        QCOMPARE(catalogShelfLabels(u"New Arrivals"_s, u"series"_s, u"Addon"_s).title,
                 u"New Series Arrivals"_s);
        // A single word is the whole name; the kind goes behind it as usual.
        QCOMPARE(catalogShelfLabels(u"Releases"_s, u"movie"_s, u"Addon"_s).title,
                 u"Releases Movies"_s);
    }

    void recentlyWatchedListsDistinctTitlesNewestFirstAtAnyProgress() {
        const QJsonArray shelf =
            buildRecentlyWatchedRow({row(u"series:a"_s, u"a:1:1"_s, 10, 600, u"Show"_s),
                                     row(u"series:a"_s, u"a:1:2"_s, 30, 600, u"Show"_s, true),
                                     row(u"movie:b"_s, u"b"_s, 20, 3000, u"Finished"_s)},
                                    {}, {}, HomeFilter::All);
        QCOMPARE(shelf.size(), 2);
        QCOMPARE(shelf.at(0).toObject().value(u"id"_s).toString(), u"a"_s);
        QCOMPARE(shelf.at(0).toObject().value(u"type"_s).toString(), u"series"_s);
        QCOMPARE(shelf.at(1).toObject().value(u"name"_s).toString(), u"Finished"_s);
    }

    void recentlyWatchedLeavesOutWhatContinueOffersAndFollowsTheFilter() {
        const QList<WatchState> states{row(u"series:a"_s, u"a:1:1"_s, 30),
                                       row(u"movie:b"_s, u"b"_s, 20),
                                       row(u"anime:kitsu:1"_s, u"kitsu:1:1"_s, 10)};
        QCOMPARE(idsOf(buildRecentlyWatchedRow(states, {}, {u"series:a"_s}, HomeFilter::All)),
                 (QStringList{u"b"_s, u"kitsu:1"_s}));
        // Anything that is not a series counts as a movie.
        QCOMPARE(idsOf(buildRecentlyWatchedRow(states, {}, {}, HomeFilter::Movie)),
                 (QStringList{u"b"_s, u"kitsu:1"_s}));
        QCOMPARE(idsOf(buildRecentlyWatchedRow(states, {}, {}, HomeFilter::Series)),
                 QStringList{u"a"_s});
    }

    void recentlyWatchedTakesNamesFromTheLibraryDropsUnnamedRowsAndStopsAtFifteen() {
        LibraryItem item;
        item.id = u"movie:b"_s;
        item.type = u"movie"_s;
        item.name = u"From library"_s;
        item.poster = u"https://p.test/b.jpg"_s;
        const QJsonArray shelf =
            buildRecentlyWatchedRow({row(u"movie:b"_s, u"b"_s, 2, 600, std::nullopt),
                                     row(u"movie:c"_s, u"c"_s, 1, 600, std::nullopt)},
                                    {item}, {}, HomeFilter::All);
        QCOMPARE(shelf.size(), 1);
        QCOMPARE(shelf.at(0).toObject(), (QJsonObject{{u"id"_s, u"b"_s},
                                                      {u"type"_s, u"movie"_s},
                                                      {u"name"_s, u"From library"_s},
                                                      {u"poster"_s, u"https://p.test/b.jpg"_s}}));

        QList<WatchState> many;
        for (int index = 0; index < 20; ++index) {
            many.append(row(u"movie:t%1"_s.arg(index), u"t%1"_s.arg(index), index, 600,
                            u"Title %1"_s.arg(index)));
        }
        const QJsonArray capped = buildRecentlyWatchedRow(many, {}, {}, HomeFilter::All);
        QCOMPARE(capped.size(), 15);
        QCOMPARE(capped.at(0).toObject().value(u"name"_s).toString(), u"Title 19"_s);
    }

    void theLibraryRowIsNewestAdditionFirstWithoutTombstones() {
        LibraryItem old;
        old.id = u"movie:a"_s;
        old.type = u"movie"_s;
        old.name = u"A"_s;
        old.addedAt = 1;
        LibraryItem recent = old;
        recent.id = u"series:kitsu:2"_s;
        recent.type = u"series"_s;
        recent.name = u"B"_s;
        recent.addedAt = 5;
        LibraryItem gone = old;
        gone.id = u"movie:z"_s;
        gone.addedAt = 9;
        gone.removedAt = 10;
        QCOMPARE(idsOf(buildLibraryRow({old, recent, gone}, {})),
                 (QStringList{u"kitsu:2"_s, u"a"_s}));
        QCOMPARE(idsOf(buildLibraryRow({old, recent, gone}, u"movie"_s)), QStringList{u"a"_s});
    }

    // ----------------------------------------------------------- languages
    void aCatalogWhoseGenreChoicesAreLanguagesOffersThem() {
        QCOMPARE(languageChoices(languageCatalog()).size(), 8);
        const QJsonObject cinemeta{
            {u"extra"_s,
             QJsonArray{QJsonObject{{u"name"_s, u"genre"_s},
                                    {u"options"_s, QJsonArray{u"Action"_s, u"Drama"_s, u"Comedy"_s,
                                                              u"Romance"_s}}},
                        QJsonObject{{u"name"_s, u"skip"_s}}}}};
        QVERIFY(languageChoices(cinemeta).isEmpty());
        const QJsonObject years{
            {u"extra"_s,
             QJsonArray{QJsonObject{{u"name"_s, u"genre"_s},
                                    {u"options"_s, QJsonArray{u"2026"_s, u"2025"_s, u"2024"_s}}}}}};
        QVERIFY(languageChoices(years).isEmpty());
        QVERIFY(languageChoices({}).isEmpty());
        QJsonObject required = languageCatalog();
        QJsonArray extra = required.value(u"extra"_s).toArray();
        QJsonObject genre = extra.at(0).toObject();
        genre.insert(u"isRequired"_s, true);
        extra[0] = genre;
        required.insert(u"extra"_s, extra);
        QVERIFY(languageChoices(required).isEmpty());
    }

    void theAccountLanguageNarrowsOnlyALanguageCatalogThatOffersIt() {
        QCOMPARE(catalogExtra(languageCatalog(), u"Tamil"_s),
                 (QMap<QString, QString>{{u"genre"_s, u"Tamil"_s}}));
        QVERIFY(catalogExtra(languageCatalog(), u"Klingon"_s).isEmpty());
        QVERIFY(catalogExtra(languageCatalog(), {}).isEmpty());
        QVERIFY(catalogExtra({}, u"Hindi"_s).isEmpty());
    }

    // -------------------------------------------------------------- paging
    void onlyACatalogThatDeclaresSkipPagesInEitherManifestForm() {
        QVERIFY(supportsSkip({{u"extra"_s, QJsonArray{QJsonObject{{u"name"_s, u"genre"_s}},
                                                      QJsonObject{{u"name"_s, u"skip"_s}}}}}));
        QVERIFY(supportsSkip({{u"extraSupported"_s, QJsonArray{u"search"_s, u"skip"_s}}}));
        QVERIFY(!supportsSkip({{u"extra"_s, QJsonArray{QJsonObject{{u"name"_s, u"genre"_s}}}}}));
        QVERIFY(!supportsSkip({}));
    }

    void aPageAddsOnlyUnseenTitlesTheGridKeepsInTheAddonOrder() {
        const QJsonArray shown{meta(u"a"_s), meta(u"b"_s)};
        const QJsonArray page{meta(u"b"_s), meta(u"c"_s), meta(u"d"_s, u"series"_s), meta(u"e"_s),
                              meta(u"c"_s)};
        const QJsonArray added = newTitles(shown, page, [](const QJsonObject& m) {
            return m.value(u"type"_s).toString() == u"movie"_s;
        });
        QCOMPARE(idsOf(added), (QStringList{u"c"_s, u"e"_s}));
    }

    void theSameIdUnderAnotherTypeIsADifferentTitle() {
        const QJsonArray added = newTitles({meta(u"a"_s)}, {meta(u"a"_s, u"series"_s)},
                                           [](const QJsonObject&) { return true; });
        QCOMPARE(added.size(), 1);
        QCOMPARE(added.at(0).toObject().value(u"type"_s).toString(), u"series"_s);
    }

    void onlyCinemetaCatalogsFeedTheFeaturedCarousel() {
        // A self-hosted server lists its own files first; the carousel still
        // shows what Cinemeta ranks.
        const auto entry = [](const QString& id, const QString& manifestId) {
            AddonEntry addon;
            addon.id = id;
            addon.manifest = QJsonObject{
                {u"id"_s, manifestId},
                {u"name"_s, id},
                {u"catalogs"_s, QJsonArray{QJsonObject{{u"type"_s, u"movie"_s}, {u"id"_s, u"top"_s}}}}};
            return addon;
        };
        const QList<BrowsableCatalog> catalogs =
            browsableCatalogs({entry(u"files"_s, u"lms.files"_s), entry(u"meta"_s, u"com.linvo.cinemeta"_s)});
        QCOMPARE(catalogs.size(), 2);
        QVERIFY(!catalogs.at(0).featured);
        QVERIFY(catalogs.at(1).featured);
    }

    void pagingStopsAtAnEmptyPageOrOneTheAddonAlreadySent() {
        const QJsonArray received{meta(u"a"_s), meta(u"b"_s)};
        QVERIFY(!hasMorePages(received, {}));
        // An add-on that ignores skip answers with its first page again.
        QVERIFY(!hasMorePages(received, {meta(u"a"_s), meta(u"b"_s)}));
        QVERIFY(hasMorePages(received, {meta(u"b"_s), meta(u"c"_s)}));
    }
};

QTEST_APPLESS_MAIN(HomeRowsTest)
#include "tst_home_rows.moc"
