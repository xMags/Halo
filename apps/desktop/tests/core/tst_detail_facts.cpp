#include "browse/DetailFacts.h"

#include <QJsonArray>
#include <QTest>

using namespace halo::core;
using Qt::Literals::StringLiterals::operator""_s;

// The cases of the retired Tauri client's tests/detailFacts.test.ts, episodePages
// and format helpers.
class DetailFactsTest : public QObject {
    Q_OBJECT

private slots:
    void availabilityGroupsByTierBestFirstGoldOnlyFor4K() {
        const auto stream = [](const QString& title, const QStringList& langs = {}) {
            QJsonArray subtitles;
            for (const QString& lang : langs) {
                subtitles.append(QJsonObject{{u"id"_s, title + lang},
                                             {u"url"_s, u"https://example.test/s"_s},
                                             {u"lang"_s, lang}});
            }
            return QJsonObject{{u"url"_s, u"https://example.test/v"_s},
                               {u"title"_s, title},
                               {u"subtitles"_s, subtitles}};
        };
        const Availability summary = summarizeAvailability(QJsonArray{
            stream(u"Movie.2025.1080p.WEB-DL.mkv"_s, {u"eng"_s}),
            stream(u"Movie.2025.2160p.WEB-DL.mkv"_s, {u"eng"_s, u"hin"_s}),
            stream(u"Movie.2025.1080p.BluRay.mkv"_s),
            stream(u"Movie.2025.480p.mkv"_s),
            stream(u"Movie.2025.mkv"_s),
        });
        QCOMPARE(summary.groups.size(), 4);
        const QStringList labels{u"4K"_s, u"FULL HD"_s, u"SD"_s, u"OTHER"_s};
        const QList<int> counts{1, 2, 1, 1};
        const QList<Medal> medals{
            {u"4K"_s, u"UHD"_s, MedalFinish::Gold},
            {u"1080p"_s, u"FHD"_s, MedalFinish::Silver},
            {u"480p"_s, std::nullopt, MedalFinish::Plain},
            {u"Other"_s, std::nullopt, MedalFinish::Plain},
        };
        for (qsizetype i = 0; i < summary.groups.size(); ++i) {
            QCOMPARE(summary.groups[i].label, labels[i]);
            QCOMPARE(summary.groups[i].count, counts[i]);
            QCOMPARE(summary.groups[i].gold, i == 0);
            QCOMPARE(summary.groups[i].medal, medals[i]);
        }
        QCOMPARE(summary.total, 5);
        QCOMPARE(summary.subtitleLanguages, 2);
    }

    void availabilityOfNothingIsEmpty() {
        const Availability summary = summarizeAvailability({});
        QVERIFY(summary.groups.isEmpty());
        QCOMPARE(summary.total, 0);
        QCOMPARE(summary.subtitleLanguages, 0);
    }

    void airDatesReadAsMonthDayYear() {
        QCOMPARE(formatAirDate(u"2012-04-01T00:00:00.000Z"_s), u"APR 01 2012"_s);
        QCOMPARE(formatAirDate(u"2011-12-25"_s), u"DEC 25 2011"_s);
        QCOMPARE(formatAirDate(u"soon"_s), QString());
        QCOMPARE(formatAirDate({}), QString());
        QCOMPARE(airYear(u"2012-04-01T00:00:00.000Z"_s), u"2012"_s);
        QCOMPARE(airYear(u"nope"_s), QString());
    }

    void runtimeReadsAsHoursAndMinutes() {
        QCOMPARE(formatRuntime(u"150 min"_s), std::optional<QString>(u"2 h 30 min"_s));
        QCOMPARE(formatRuntime(u"120 min"_s), std::optional<QString>(u"2 h"_s));
        QCOMPARE(formatRuntime(u"45 min"_s), std::optional<QString>(u"45 min"_s));
        QCOMPARE(formatRuntime(u"soon"_s), std::optional<QString>(u"soon"_s));
        // A length no number holds is shown as written, not overflowed.
        QCOMPARE(formatRuntime(u"99999999h"_s), std::optional<QString>(u"99999999h"_s));
        QCOMPARE(formatRuntime(u"99999999999999999999 min"_s),
                 std::optional<QString>(u"99999999999999999999 min"_s));
        QCOMPARE(formatRuntime({}), std::nullopt);
        // Like the TypeScript rule: without an "m" the 46 is not read.
        QCOMPARE(runtimeMinutes(u"2h46"_s), std::optional<int>(120));
        QCOMPARE(runtimeMinutes(u"2 h 46 min"_s), std::optional<int>(166));
        QCOMPARE(runtimeMinutes(u"148"_s), std::optional<int>(148));
        QCOMPARE(runtimeMinutes(u"7"_s), std::nullopt);
    }

    void tagsNameEpisodes() {
        QCOMPARE(episodeTag(1, 2), std::optional<QString>(u"S01E02"_s));
        QCOMPARE(episodeTag(std::nullopt, 2), std::nullopt);
        // Shown without the padding; anything else passes through.
        QCOMPARE(halo::core::episodeLabel(u"S01E02"_s), u"S1 E2"_s);
        QCOMPARE(halo::core::episodeLabel(u"S12E104"_s), u"S12 E104"_s);
        QCOMPARE(halo::core::episodeLabel(u"MOVIE"_s), u"MOVIE"_s);
        QCOMPARE(halo::core::episodeLabel(QString()), QString());
        QCOMPARE(videoIdTag(u"tt1"_s, u"tt1"_s), u"MOVIE"_s);
        QCOMPARE(videoIdTag(u"tt1:2:4"_s, u"tt1"_s), u"S02E04"_s);
        QCOMPARE(videoIdTag(u"kitsu:123:5"_s, u"kitsu:123"_s), u"SERIES"_s);
        QCOMPARE(videoIdTag(u"tt1:x:4"_s, u"tt1"_s), u"SERIES"_s);
    }

    void creditsPreferThePicturedCastCloseWithDirectorsAndNeverRepeat() {
        const QJsonObject meta{
            {u"cast"_s, QJsonArray{u"Plain Name"_s}},
            {u"director"_s, QJsonArray{u"Mohit Suri"_s, u"aneet padda"_s}},
            {u"app_extras"_s,
             QJsonObject{
                 {u"cast"_s, QJsonArray{QJsonObject{{u"name"_s, u"Ahaan Panday"_s},
                                                    {u"character"_s, u"Krish Kapoor"_s},
                                                    {u"photo"_s, u"https://img.test/a.jpg"_s}},
                                        QJsonObject{{u"name"_s, u"Aneet Padda"_s},
                                                    {u"character"_s, u"Vaani Batra"_s}}}}}}};
        const QList<Credit> credits = creditsOf(meta);
        QCOMPARE(credits.size(), 3);
        QCOMPARE(credits.at(0).role, std::optional<QString>(u"Krish Kapoor"_s));
        QCOMPARE(credits.at(0).photo, std::optional<QString>(u"https://img.test/a.jpg"_s));
        QCOMPARE(credits.at(1).photo, std::nullopt);
        QCOMPARE(credits.at(2).name, u"Mohit Suri"_s);
        QCOMPARE(credits.at(2).role, std::optional<QString>(u"Director"_s));
    }

    void aCastEntryKeepsAValidTmdbId() {
        const QJsonArray cast{QJsonObject{{u"name"_s, u"Server"_s}, {u"tmdbId"_s, 11}},
                              QJsonObject{{u"name"_s, u"Addon"_s}, {u"id"_s, 12}},
                              QJsonObject{{u"name"_s, u"Text"_s}, {u"id"_s, u"13"_s}},
                              QJsonObject{{u"name"_s, u"Fraction"_s}, {u"tmdbId"_s, 1.5}},
                              QJsonObject{{u"name"_s, u"Zero"_s}, {u"id"_s, 0}}};
        const QList<Credit> credits =
            creditsOf({{u"app_extras"_s, QJsonObject{{u"cast"_s, cast}}}});
        QCOMPARE(credits.at(0).tmdbId, std::optional<qint64>(11));
        QCOMPARE(credits.at(1).tmdbId, std::optional<qint64>(12));
        QCOMPARE(credits.at(2).tmdbId, std::nullopt);
        QCOMPARE(credits.at(3).tmdbId, std::nullopt);
        QCOMPARE(credits.at(4).tmdbId, std::nullopt);
    }

    void creditsFallBackToThePlainCastNames() {
        const QList<Credit> credits = creditsOf({{u"cast"_s, QJsonArray{u"Tim Robbins"_s}}});
        QCOMPARE(credits,
                 (QList<Credit>{{u"Tim Robbins"_s, std::nullopt, std::nullopt, std::nullopt}}));
    }

    void aCastCardSearchesImdbForTheName() {
        QCOMPARE(personSearchUrl(u" Aneet Padda "_s),
                 u"https://www.imdb.com/find/?q=Aneet%20Padda&s=nm"_s);
    }

    void theTrailerLinksToYoutubeOnlyForARealId() {
        QCOMPARE(trailerUrl({{u"trailerStreams"_s,
                              QJsonArray{QJsonObject{{u"ytId"_s, u"PLl99DlL6b4"_s}}}}}),
                 std::optional<QString>(u"https://www.youtube.com/watch?v=PLl99DlL6b4"_s));
        QCOMPARE(trailerUrl({{u"trailers"_s, QJsonArray{QJsonObject{{u"source"_s, u"clip123456"_s},
                                                                    {u"type"_s, u"Clip"_s}},
                                                        QJsonObject{{u"source"_s, u"xyXX8LXiNJ4"_s},
                                                                    {u"type"_s, u"Trailer"_s}}}}}),
                 std::optional<QString>(u"https://www.youtube.com/watch?v=xyXX8LXiNJ4"_s));
        QCOMPARE(trailerUrl({{u"trailerStreams"_s,
                              QJsonArray{QJsonObject{{u"ytId"_s, u"x&list=evil"_s}}}}}),
                 std::nullopt);
        QCOMPARE(trailerUrl({}), std::nullopt);
    }

    void aboutRowsKeepOnlyTheFactsSent() {
        const auto rows = aboutRows({{u"director"_s, QJsonArray{u"A"_s}},
                                     {u"released"_s, u"2025-07-18T00:00:00.000Z"_s},
                                     {u"country"_s, u"India"_s},
                                     {u"awards"_s, u"  "_s}});
        QCOMPARE(rows.size(), 3);
        QCOMPARE(rows.at(1), (std::pair<QString, QString>{u"Released"_s, u"18 July 2025"_s}));
        QCOMPARE(formatReleaseDate(u"not a date"_s), std::nullopt);
    }

    void longSeasonsPageInTwentyFives() {
        QJsonArray episodes;
        for (int n = 1; n <= 60; ++n) {
            episodes.append(QJsonObject{{u"id"_s, u"v%1"_s.arg(n)}, {u"episode"_s, n}});
        }
        const QList<EpisodePage> pages = episodePages(episodes);
        QCOMPARE(pages.size(), 3);
        QCOMPARE(pages.at(0).label, u"Episodes 1–25"_s);
        QCOMPARE(pages.at(2).label, u"Episodes 51–60"_s);
        QCOMPARE(pageContaining(pages, u"v30"_s), 1);
        QCOMPARE(pageContaining(pages, u"nope"_s), 0);
        QCOMPARE(pageContaining(pages, {}), 0);
        QCOMPARE(episodePages(QJsonArray{QJsonObject{{u"episode"_s, 7}}}).at(0).label,
                 u"Episode 7"_s);
        QVERIFY(episodePages({}).isEmpty());
    }

    void aFilmIsLookedUpByItsDefaultVideoId() {
        QCOMPARE(
            movieVideoId({{u"id"_s, u"tmdb:1"_s},
                          {u"behaviorHints"_s, QJsonObject{{u"defaultVideoId"_s, u" tt9 "_s}}}}),
            u"tt9"_s);
        QCOMPARE(movieVideoId({{u"id"_s, u"tt1"_s}}), u"tt1"_s);
        QVERIFY(playableFromPreview({{u"id"_s, u"tt1"_s}}));
        QVERIFY(!playableFromPreview({{u"id"_s, u"tmdb:1"_s}}));
        QVERIFY(playableFromPreview(
            {{u"id"_s, u"tmdb:1"_s},
             {u"behaviorHints"_s, QJsonObject{{u"defaultVideoId"_s, u"tt9"_s}}}}));
    }
};

QTEST_APPLESS_MAIN(DetailFactsTest)
#include "tst_detail_facts.moc"
