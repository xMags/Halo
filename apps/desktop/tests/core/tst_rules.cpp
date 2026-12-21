#include "api/Bounded.h"
#include "rules/NextVideo.h"
#include "rules/Ranking.h"
#include "rules/SearchResults.h"
#include "rules/StatusVideo.h"
#include "rules/StreamInfo.h"
#include "subtitles/Languages.h"
#include "subtitles/SubtitleLook.h"
#include "subtitles/TrackGroups.h"
#include "vectors.h"

#include <QJsonArray>
#include <QTest>

#include <cmath>
#include <limits>

using namespace halo::core;
using Qt::Literals::StringLiterals::operator""_s;

// Every rule here is held to the shared vectors in
// `packages/core/test/vectors/`, which the TypeScript tests read too: a rule
// that drifts from its twin fails on one side or the other.

namespace {

QJsonArray cases(const QString& file, const QString& key) {
    return halo::testing::loadVectors(file).value(key).toArray();
}

std::optional<QString> stringOrNull(const QJsonValue& value) {
    if (!value.isString()) {
        return std::nullopt;
    }
    return value.toString();
}

QStringList stringList(const QJsonValue& value) {
    QStringList list;
    for (const QJsonValue& item : value.toArray()) {
        list.append(item.toString());
    }
    return list;
}

}  // namespace

class LanguagesTest : public QObject {
    Q_OBJECT

private slots:
    void labels() {
        const QJsonArray rows = cases(u"languages.json"_s, u"labels"_s);
        QVERIFY(rows.size() > 5);
        for (const QJsonValue& row : rows) {
            const QJsonObject entry = row.toObject();
            QCOMPARE(languageLabel(entry.value(u"code"_s).toString()),
                     entry.value(u"label"_s).toString());
        }
    }

    void pickerOptions() {
        const QStringList expected =
            stringList(halo::testing::loadVectors(u"languages.json"_s).value(u"options"_s));
        QStringList actual;
        for (const LanguageOption& option : languageOptions()) {
            actual.append(option.code);
            QVERIFY(!option.label.isEmpty());
        }
        QCOMPARE(actual, expected);
    }

    void matching() {
        const QJsonArray rows = cases(u"languages.json"_s, u"matches"_s);
        QVERIFY(rows.size() > 10);
        for (const QJsonValue& row : rows) {
            const QJsonObject entry = row.toObject();
            QCOMPARE_EQ(languageMatches(entry.value(u"tag"_s).toString(),
                                        entry.value(u"preferred"_s).toString()),
                        entry.value(u"match"_s).toBool());
        }
    }

    void rankAmongWanted() {
        const QStringList wanted{u"eng"_s, u"spa"_s};
        QCOMPARE(languageRank(u"en-US"_s, wanted), 0);
        QCOMPARE(languageRank(u"Spanish"_s, wanted), 1);
        QCOMPARE(languageRank(u"fre"_s, wanted), -1);
        QCOMPARE(languageRank(QString(), wanted), -1);
        // No first choice: the second still counts, as the second.
        QCOMPARE(languageRank(u"es"_s, {QString(), u"spa"_s}), 1);
        QCOMPARE(languageRank(u"eng"_s, {QString(), QString()}), -1);
    }

    void aLanguageHasOneNameHoweverItIsTagged() {
        for (const QString& tag : {u"en"_s, u"eng"_s, u"en-US"_s, u"English"_s, u" ENG "_s}) {
            QCOMPARE(trackLanguageName(tag), u"English"_s);
        }
        QCOMPARE(trackLanguageName(u"zh-Hans"_s), u"Chinese"_s);
        QCOMPARE(trackLanguageName(u"pt-BR"_s), languageLabel(u"pob"_s));
        // Not a language known here: the tag as given.
        QCOMPARE(trackLanguageName(u" klingon "_s), u"klingon"_s);
    }

    void tracksGatherByLanguageWantedFirst() {
        const QList<LanguageTrack> tracks{
            {u"fre"_s, false}, {u"en"_s, false},      {u"spa"_s, false}, {QString(), false},
            {u"eng"_s, false}, {u"English"_s, false}, {u"ara"_s, true},  {u"es-419"_s, false}};
        const QList<LanguageGroup> groups = groupByLanguage(tracks, {u"spa"_s, u"eng"_s});
        QCOMPARE(groups.size(), 5);
        // Wanted, most wanted first; then the one that is on; then by name;
        // untagged last.
        QCOMPARE(groups.at(0).name, u"Spanish"_s);
        QCOMPARE(groups.at(0).members, (QList<qsizetype>{2, 7}));
        QCOMPARE(groups.at(0).rank, 0);
        QCOMPARE(groups.at(1).name, u"English"_s);
        QCOMPARE(groups.at(1).members, (QList<qsizetype>{1, 4, 5}));
        QCOMPARE(groups.at(2).name, u"Arabic"_s);
        QVERIFY(groups.at(2).selected);
        QCOMPARE(groups.at(3).name, u"French"_s);
        QCOMPARE(groups.at(4).name, QString());
        QCOMPARE(groups.at(4).members, (QList<qsizetype>{3}));
        // Nothing wanted: by name, the one that is on first.
        const QList<LanguageGroup> plain = groupByLanguage(tracks, {});
        QCOMPARE(plain.at(0).name, u"Arabic"_s);
        QCOMPARE(plain.at(1).name, u"English"_s);
    }

    void subtitleLookReadsSafely() {
        using halo::core::kMaxSubtitleRaise;
        using halo::core::subtitleBackground;
        using halo::core::subtitleColorIndex;
        using halo::core::subtitleRaise;
        QCOMPARE(subtitleColorIndex({}), 0);
        QCOMPARE(subtitleColorIndex({{u"subtitleColor"_s, u"yellow"_s}}), 1);
        QCOMPARE(subtitleColorIndex({{u"subtitleColor"_s, u"#FF00FF"_s}}), 0);
        QCOMPARE(subtitleRaise({}), 0);
        QCOMPARE(subtitleRaise({{u"subtitlePositionPercent"_s, 12}}), 12);
        QCOMPARE(subtitleRaise({{u"subtitlePositionPercent"_s, 400}}), kMaxSubtitleRaise);
        QCOMPARE(subtitleRaise({{u"subtitlePositionPercent"_s, -3}}), 0);
        QCOMPARE(subtitleRaise({{u"subtitlePositionPercent"_s, u"high"_s}}), 0);
        QVERIFY(!subtitleBackground({}));
        QVERIFY(subtitleBackground({{u"subtitleBackground"_s, true}}));
    }

    void variants() {
        const QJsonArray rows = cases(u"languages.json"_s, u"variants"_s);
        QVERIFY(rows.size() > 5);
        for (const QJsonValue& row : rows) {
            const QJsonObject entry = row.toObject();
            QCOMPARE(languageCodeVariants(entry.value(u"code"_s).toString()),
                     stringList(entry.value(u"variants"_s)));
        }
    }
};

class NextVideoTest : public QObject {
    Q_OBJECT

private slots:
    void followers() {
        const QJsonArray rows = cases(u"next-video.json"_s, u"cases"_s);
        QVERIFY(rows.size() > 8);
        for (const QJsonValue& row : rows) {
            const QJsonObject entry = row.toObject();
            const auto next =
                nextVideo(entry.value(u"videos"_s).toArray(), entry.value(u"current"_s).toString(),
                          static_cast<qint64>(entry.value(u"now"_s).toDouble()));
            const QJsonValue expected = entry.value(u"next"_s);
            if (expected.isNull()) {
                QVERIFY2(!next.has_value(), qPrintable(entry.value(u"name"_s).toString()));
            } else {
                QVERIFY2(next.has_value(), qPrintable(entry.value(u"name"_s).toString()));
                QCOMPARE(next->value(u"id"_s).toString(), expected.toString());
            }
        }
    }
};

class StatusVideoTest : public QObject {
    Q_OBJECT

private:
    static QString kindName(const std::optional<StatusVideoKind>& kind) {
        if (!kind.has_value()) {
            return {};
        }
        switch (*kind) {
        case StatusVideoKind::Downloading:
            return u"downloading"_s;
        case StatusVideoKind::Failed:
            return u"failed"_s;
        case StatusVideoKind::Limit:
            return u"limit"_s;
        case StatusVideoKind::Unknown:
            break;
        }
        return u"unknown"_s;
    }

private slots:
    void answers() {
        const QJsonArray rows = cases(u"status-video.json"_s, u"answers"_s);
        QVERIFY(rows.size() > 20);
        for (const QJsonValue& row : rows) {
            const QJsonObject entry = row.toObject();
            PlaybackAnswer answer;
            answer.url = entry.value(u"url"_s).toString();
            answer.contentType = stringOrNull(entry.value(u"contentType"_s));
            if (entry.value(u"totalBytes"_s).isDouble()) {
                answer.totalBytes = static_cast<qint64>(entry.value(u"totalBytes"_s).toDouble());
            }
            std::optional<qint64> declared;
            if (entry.value(u"videoSize"_s).isDouble()) {
                declared = static_cast<qint64>(entry.value(u"videoSize"_s).toDouble());
            }
            QCOMPARE(kindName(statusVideoKind(answer, entry.value(u"bySize"_s).toBool(), declared)),
                     entry.value(u"kind"_s).toString());
        }
    }

    void theTotalSizeComesFromContentRangeNeverARangedLength() {
        QCOMPARE(totalBytesOf(206, u"bytes 0-0/118743"_s, u"1"_s), std::optional<qint64>(118743));
        QCOMPARE(totalBytesOf(206, u"bytes 0-0/*"_s, u"1"_s), std::nullopt);
        QCOMPARE(totalBytesOf(206, {}, u"1"_s), std::nullopt);
        QCOMPARE(totalBytesOf(200, {}, u" 500000 "_s), std::optional<qint64>(500000));
        QCOMPARE(totalBytesOf(200, {}, u"abc"_s), std::nullopt);
        QCOMPARE(totalBytesOf(404, u"bytes 0-0/5"_s, u"5"_s), std::nullopt);
    }

    void everyClipHasWordsOfItsOwn() {
        for (const StatusVideoKind kind : {StatusVideoKind::Downloading, StatusVideoKind::Failed,
                                           StatusVideoKind::Limit, StatusVideoKind::Unknown}) {
            const StatusVideoCopy copy = statusVideoCopy(kind);
            QVERIFY(!copy.title.isEmpty());
            QVERIFY(!copy.text.isEmpty());
        }
    }
};

class StreamInfoTest : public QObject {
    Q_OBJECT

private:
    static std::optional<Quality> qualityFromName(const std::optional<QString>& name) {
        if (!name.has_value()) {
            return std::nullopt;
        }
        for (const Quality quality : {Quality::P2160, Quality::P1440, Quality::P1080, Quality::P720,
                                      Quality::P480, Quality::Sd}) {
            if (qualityName(quality) == *name) {
                return quality;
            }
        }
        return std::nullopt;
    }

private slots:
    void streams() {
        const QJsonArray rows = cases(u"stream-info.json"_s, u"streams"_s);
        QVERIFY(rows.size() > 50);
        for (const QJsonValue& row : rows) {
            const QJsonObject entry = row.toObject();
            const QByteArray name = entry.value(u"name"_s).toString().toUtf8();
            const QJsonObject expect = entry.value(u"expect"_s).toObject();
            const StreamInfo info = parseStreamInfo(entry.value(u"stream"_s).toObject());

            QVERIFY2(info.filename == expect.value(u"filename"_s).toString(), name.constData());
            const std::optional<Quality> quality =
                qualityFromName(stringOrNull(expect.value(u"quality"_s)));
            QVERIFY2(info.quality == quality, name.constData());
            QVERIFY2(info.dynamicRange == stringOrNull(expect.value(u"dynamicRange"_s)),
                     name.constData());
            QVERIFY2(info.codec == stringOrNull(expect.value(u"codec"_s)), name.constData());
            QVERIFY2(info.audio == stringOrNull(expect.value(u"audio"_s)), name.constData());
            const QJsonValue size = expect.value(u"sizeBytes"_s);
            QVERIFY2(info.sizeBytes == (size.isDouble() ? std::optional<qint64>(
                                                              static_cast<qint64>(size.toDouble()))
                                                        : std::nullopt),
                     name.constData());
            const QJsonValue cached = expect.value(u"cached"_s);
            QVERIFY2(info.cached ==
                         (cached.isBool() ? std::optional<bool>(cached.toBool()) : std::nullopt),
                     name.constData());
            QVERIFY2(info.languages == stringList(expect.value(u"languages"_s)), name.constData());
            QVERIFY2(info.detail == expect.value(u"detail"_s).toString(), name.constData());
            QVERIFY2(hasIdentifyingFilename(info) == entry.value(u"identifying"_s).toBool(),
                     name.constData());
        }
    }

    // A size no file has is no size, never a negative one.
    void aSizeBeyondAnyFileIsDropped() {
        const StreamInfo info = parseStreamInfo(
            QJsonObject{{u"name"_s, u"Add-on"_s},
                        {u"title"_s, u"Film.mkv\n10000000000000000000 GB"_s}});
        QVERIFY(!info.sizeBytes.has_value() || *info.sizeBytes > 0);
        const StreamInfo hinted = parseStreamInfo(QJsonObject{
            {u"name"_s, u"Add-on"_s},
            {u"behaviorHints"_s, QJsonObject{{u"videoSize"_s, 1e30}}}});
        QVERIFY(!hinted.sizeBytes.has_value() || *hinted.sizeBytes > 0);
    }

    void numbersAreCastOnlyWhenTheyFit() {
        using halo::core::boundedCast;
        QCOMPARE(boundedCast<int>(42.9), std::optional(42));
        QCOMPARE(boundedCast<int>(-42.9), std::optional(-42));
        QCOMPARE(boundedCast<int>(2147483647.0), std::optional(2147483647));
        QVERIFY(!boundedCast<int>(2147483648.0).has_value());
        QVERIFY(!boundedCast<int>(1e12).has_value());
        QCOMPARE(boundedCast<int>(-2147483648.0), std::optional(-2147483647 - 1));
        QVERIFY(!boundedCast<qint64>(1e19).has_value());
        QVERIFY(!boundedCast<qint64>(9223372036854775808.0).has_value());
        QVERIFY(!boundedCast<quint64>(-1.0).has_value());
        QVERIFY(!boundedCast<quint64>(1e30).has_value());
        QVERIFY(!boundedCast<int>(std::nan("")).has_value());
        QVERIFY(!boundedCast<int>(std::numeric_limits<double>::infinity()).has_value());
    }

    void tiers() {
        const QJsonArray rows = cases(u"stream-info.json"_s, u"tiers"_s);
        QCOMPARE(rows.size(), 7);
        for (const QJsonValue& row : rows) {
            const QJsonObject entry = row.toObject();
            const std::optional<Quality> quality =
                qualityFromName(stringOrNull(entry.value(u"quality"_s)));
            QCOMPARE(qualityTier(quality), entry.value(u"tier"_s).toString());
            QCOMPARE(qualityResolution(quality), stringOrNull(entry.value(u"resolution"_s)));
            QCOMPARE(qualityRank(quality), entry.value(u"rank"_s).toInt());
        }
    }
};

class SearchResultsTest : public QObject {
    Q_OBJECT

private:
    static QJsonArray rows(const QString& key) { return cases(u"search-results.json"_s, key); }

private slots:
    void folding() {
        QVERIFY(rows(u"folded"_s).size() > 8);
        for (const QJsonValue& row : rows(u"folded"_s)) {
            const QJsonObject entry = row.toObject();
            QCOMPARE(foldedText(entry.value(u"text"_s).toString()),
                     entry.value(u"folded"_s).toString());
        }
    }

    void relevance() {
        QVERIFY(rows(u"relevance"_s).size() > 20);
        for (const QJsonValue& row : rows(u"relevance"_s)) {
            const QJsonObject entry = row.toObject();
            QVERIFY2(nameRelevance(entry.value(u"name"_s).toString(),
                                   entry.value(u"query"_s).toString()) ==
                         entry.value(u"relevance"_s).toInt(),
                     qPrintable(entry.value(u"name"_s).toString() + u" | "_s +
                                entry.value(u"query"_s).toString()));
        }
    }

    void ordering() {
        const QJsonObject order =
            halo::testing::loadVectors(u"search-results.json"_s).value(u"byRelevance"_s).toObject();
        QJsonArray metas;
        int key = 0;
        for (const QJsonValue& name : order.value(u"names"_s).toArray()) {
            metas.append(QJsonObject{{u"name"_s, name}, {u"key"_s, QString::number(key++)}});
        }
        QStringList keys;
        for (const QJsonValue& meta : byRelevance(metas, order.value(u"query"_s).toString())) {
            keys.append(meta.toObject().value(u"key"_s).toString());
        }
        QCOMPARE(keys, stringList(order.value(u"order"_s)));
    }

    void years() {
        QVERIFY(rows(u"releaseYear"_s).size() > 5);
        for (const QJsonValue& row : rows(u"releaseYear"_s)) {
            const QJsonObject entry = row.toObject();
            QCOMPARE(releaseYear(stringOrNull(entry.value(u"info"_s))),
                     stringOrNull(entry.value(u"year"_s)));
        }
    }

    void identities() {
        QVERIFY(rows(u"identities"_s).size() > 4);
        for (const QJsonValue& row : rows(u"identities"_s)) {
            const QJsonObject entry = row.toObject();
            QCOMPARE(titleIdentities(entry.value(u"meta"_s).toObject()),
                     stringList(entry.value(u"identities"_s)));
        }
    }

    void yearsOutOfNames() {
        for (const QJsonValue& row : rows(u"yearOutOfName"_s)) {
            const QJsonObject entry = row.toObject();
            QCOMPARE(withYearOutOfName(entry.value(u"meta"_s).toObject()),
                     entry.value(u"result"_s).toObject());
        }
    }

    void posters() {
        QVERIFY(rows(u"noPoster"_s).size() > 8);
        for (const QJsonValue& row : rows(u"noPoster"_s)) {
            const QJsonObject entry = row.toObject();
            QCOMPARE_EQ(hasNoPoster(entry.value(u"meta"_s).toObject()),
                        entry.value(u"none"_s).toBool());
        }
    }

    void codesAndIds() {
        for (const QJsonValue& row : rows(u"productCodes"_s)) {
            const QJsonObject entry = row.toObject();
            QCOMPARE_EQ(isProductCodeName(entry.value(u"name"_s).toString()),
                        entry.value(u"code"_s).toBool());
        }
        for (const QJsonValue& row : rows(u"imdbIds"_s)) {
            const QJsonObject entry = row.toObject();
            QCOMPARE_EQ(isImdbId(entry.value(u"id"_s).toString()), entry.value(u"imdb"_s).toBool());
        }
        // A whole-text rule ends at the end of the text, not before a final
        // line break (which `$` alone allows here and JavaScript does not).
        QVERIFY(!isImdbId(u"tt0133093\n"_s));
    }

    void copies() {
        QVERIFY(rows(u"copies"_s).size() > 6);
        for (const QJsonValue& row : rows(u"copies"_s)) {
            const QJsonObject entry = row.toObject();
            const QByteArray name = entry.value(u"name"_s).toString().toUtf8();
            const QJsonObject kept = entry.value(u"kept"_s).toObject();
            const QJsonObject other = entry.value(u"other"_s).toObject();
            QVERIFY2(mergeCopies(kept, other) == entry.value(u"merged"_s).toObject(),
                     name.constData());
            QVERIFY2(fillMissingDetails(kept, other) == entry.value(u"filled"_s).toObject(),
                     name.constData());
        }
    }

    void uniqueness() {
        for (const QJsonValue& row : rows(u"unique"_s)) {
            const QJsonObject entry = row.toObject();
            QStringList keys;
            for (const QJsonValue& meta : uniqueMetas(entry.value(u"metas"_s).toArray())) {
                keys.append(metaKey(meta.toObject()));
            }
            QCOMPARE(keys, stringList(entry.value(u"unique"_s)));
        }
    }
};

class RankingTest : public QObject {
    Q_OBJECT

private:
    static std::optional<Quality> qualityFromName(const QJsonValue& value) {
        if (!value.isString()) {
            return std::nullopt;
        }
        for (const Quality quality : {Quality::P2160, Quality::P1440, Quality::P1080, Quality::P720,
                                      Quality::P480, Quality::Sd}) {
            if (qualityName(quality) == value.toString()) {
                return quality;
            }
        }
        return std::nullopt;
    }

private slots:
    void vectors() {
        const QJsonArray rows = cases(u"source-ranking.json"_s, u"ranking"_s);
        QVERIFY(rows.size() >= 20);
        for (const QJsonValue& row : rows) {
            const QJsonObject entry = row.toObject();
            const QByteArray name = entry.value(u"name"_s).toString().toUtf8();
            const QJsonObject device = entry.value(u"device"_s).toObject();
            std::vector<RankableSource> sources;
            QStringList ids;
            for (const QJsonValue& value : entry.value(u"sources"_s).toArray()) {
                const QJsonObject source = value.toObject();
                ids.append(source.value(u"id"_s).toString());
                RankableSource rankable;
                if (source.value(u"cached"_s).isBool()) {
                    rankable.cached = source.value(u"cached"_s).toBool();
                }
                rankable.quality = qualityFromName(source.value(u"quality"_s));
                rankable.hdr = source.value(u"hdr"_s).toBool();
                if (source.value(u"sizeBytes"_s).isDouble()) {
                    rankable.sizeBytes =
                        static_cast<qint64>(source.value(u"sizeBytes"_s).toDouble());
                }
                rankable.neededMbps = source.value(u"neededMbps"_s).toDouble();
                sources.push_back(rankable);
            }
            const std::vector<SourceRank> ranks =
                rankSources(sources, {device.value(u"lineMbps"_s).toDouble()});

            QStringList order(ids.size());
            for (std::size_t index = 0; index < ranks.size(); ++index) {
                QVERIFY2(ranks[index].rank >= 0 && ranks[index].rank < ids.size(),
                         name.constData());
                order[ranks[index].rank] = ids[static_cast<qsizetype>(index)];
            }
            QVERIFY2(order == stringList(entry.value(u"order"_s)), name.constData());
            const QJsonObject fit = entry.value(u"fit"_s).toObject();
            for (std::size_t index = 0; index < ranks.size(); ++index) {
                QVERIFY2(fitName(ranks[index].fit) ==
                             fit.value(ids[static_cast<qsizetype>(index)]).toString(),
                         name.constData());
            }
        }
    }

    void lineSpeed() {
        const QJsonArray rows = cases(u"source-ranking.json"_s, u"lineSpeed"_s);
        QVERIFY(rows.size() >= 10);
        for (const QJsonValue& row : rows) {
            const QJsonObject entry = row.toObject();
            QVERIFY2(foldLineSpeed(entry.value(u"previous"_s).toDouble(),
                                   entry.value(u"sessionPeak"_s).toDouble(),
                                   entry.value(u"stalled"_s).toBool()) ==
                         entry.value(u"expect"_s).toDouble(),
                     qPrintable(entry.value(u"name"_s).toString()));
        }
    }

    void aPeakThatIsNotAFiniteNumberKeepsTheReading() {
        constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
        constexpr double kInfinity = std::numeric_limits<double>::infinity();
        QCOMPARE(foldLineSpeed(50, kNaN, true), 50.0);
        QCOMPARE(foldLineSpeed(50, kInfinity, false), 50.0);
        QCOMPARE(foldLineSpeed(kNaN, kNaN, false), 0.0);
        QCOMPARE(foldLineSpeed(kNaN, 12, false), 12.0);
    }

    void neededBitrateIsSizeOverRuntimeInMegabits() {
        QCOMPARE(neededMbps(4'500'000'000, 3600), 10.0);
        QCOMPARE(neededMbps(std::nullopt, 3600), 0.0);
        QCOMPARE(neededMbps(4'500'000'000, 0), 0.0);
        QCOMPARE(neededMbps(0, 3600), 0.0);
    }

    void inputsAreNormalised() {
        constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
        const StreamRankingInput none = normalizeRankingInput({});
        QCOMPARE(none.lineMbps, 0.0);
        QCOMPARE(none.runtimeSeconds, 0);

        const StreamRankingInput rounded = normalizeRankingInput({87.456, 5400});
        QCOMPARE(rounded.lineMbps, 87.46);
        QCOMPARE(rounded.runtimeSeconds, 5400);

        const StreamRankingInput broken = normalizeRankingInput({kNaN, 10'000'000});
        QCOMPARE(broken.lineMbps, 0.0);
        QCOMPARE(broken.runtimeSeconds, 0);

        // A reading too small to write in plain decimals rounds to unknown.
        QCOMPARE(normalizeRankingInput({1e-7, 0}).lineMbps, 0.0);
        QVERIFY(sameRankingInput(normalizeRankingInput({10, 0}), {10, 0}));
        QVERIFY(!sameRankingInput(normalizeRankingInput({10, 0}), normalizeRankingInput({11, 0})));
    }

    void aStreamsAnswerIsAnnotatedAcrossAddonsWithoutRegrouping() {
        const auto stream = [](const QString& url, const QString& title) {
            return QJsonObject{{u"url"_s, url}, {u"title"_s, title}};
        };
        QJsonObject withHalo = stream(u"https://cdn.test/4"_s, u"Film.1080p [RD+] 5 GB"_s);
        // Anything a stream already claims is replaced, never trusted.
        withHalo.insert(u"halo"_s, QJsonObject{{u"rank"_s, 0}, {u"fit"_s, u"fits"_s}});
        const QJsonObject result{
            {u"results"_s,
             QJsonArray{
                 QJsonObject{
                     {u"addon"_s, QJsonObject{{u"id"_s, u"a"_s}}},
                     {u"streams"_s,
                      QJsonArray{stream(u"https://cdn.test/1"_s, u"Film.2160p.Remux [RD+] 60 GB"_s),
                                 stream(u"https://cdn.test/2"_s, u"Film.720p 1 GB"_s)}}},
                 QJsonObject{{u"addon"_s, QJsonObject{{u"id"_s, u"b"_s}}},
                             {u"streams"_s, QJsonArray{stream(u"https://cdn.test/3"_s,
                                                              u"Film.2160p.WEB [RD+] 10 GB"_s),
                                                       withHalo}}},
             }},
            {u"errors"_s, QJsonArray{QJsonObject{{u"id"_s, u"c"_s}}}},
        };
        // Two hours on a measured 20 Mbps line: a budget of 14 Mbps.
        const QJsonObject ranked = rankStreamResults(result, {20, 7200});

        QCOMPARE(ranked.value(u"errors"_s), result.value(u"errors"_s));
        const QJsonArray groups = ranked.value(u"results"_s).toArray();
        QCOMPARE(groups.size(), 2);
        QStringList urls;
        QList<int> positions;
        QStringList fits;
        for (const QJsonValue& group : groups) {
            for (const QJsonValue& value : group.toObject().value(u"streams"_s).toArray()) {
                const QJsonObject annotated = value.toObject();
                urls.append(annotated.value(u"url"_s).toString());
                const auto rank = readSourceRank(annotated.value(u"halo"_s));
                QVERIFY(rank.has_value());
                positions.append(rank->rank);
                fits.append(fitName(rank->fit));
            }
        }
        // Groups and streams keep their order.
        QCOMPARE(urls, (QStringList{u"https://cdn.test/1"_s, u"https://cdn.test/2"_s,
                                    u"https://cdn.test/3"_s, u"https://cdn.test/4"_s}));
        // The 60 GB remux is 66 Mbps: over budget, and last of the cached.
        QCOMPARE(fits.at(0), u"overBudget"_s);
        // The 10 GB 4K fits (11 Mbps) and leads; the 5 GB 1080p follows.
        QCOMPARE(positions.at(2), 0);
        QCOMPARE(positions.at(3), 1);
    }

    void aStreamIsHdrWhenItsReleaseNamesADynamicRange() {
        const auto hdr = [](const QString& title) {
            return rankableStream(QJsonObject{{u"url"_s, u"https://cdn.test/1"_s}, {u"title"_s, title}},
                                  7200)
                .hdr;
        };
        QVERIFY(hdr(u"Film.2160p.DV.HDR10.HEVC 20 GB"_s));
        QVERIFY(!hdr(u"Film.2160p.HEVC 20 GB"_s));
    }

    void thePickOnA4kTitleIsASensibleHdrEncodeNotTheBiggestRemux() {
        const auto stream = [](const QString& url, const QString& title) {
            return QJsonObject{{u"url"_s, url}, {u"title"_s, title}};
        };
        const QJsonObject result{
            {u"results"_s,
             QJsonArray{QJsonObject{
                 {u"addon"_s, QJsonObject{{u"id"_s, u"a"_s}}},
                 {u"streams"_s,
                  QJsonArray{
                      stream(u"https://cdn.test/fhd"_s, u"Film.1080p.BluRay.x264 [RD+] 13.3 GB"_s),
                      stream(u"https://cdn.test/remux"_s,
                             u"Film.2160p.Remux.DV.HDR10 [RD+] 118 GB"_s),
                      stream(u"https://cdn.test/encode"_s,
                             u"Film.2160p.BluRay.HDR10.x265 [RD+] 28 GB"_s),
                      stream(u"https://cdn.test/sdr"_s, u"Film.2160p.WEB-DL.x265 [RD+] 30 GB"_s)}}}}},
            {u"errors"_s, QJsonArray()},
        };
        // A 2-hour film on a measured 500 Mbps line: every file fits the line.
        const QJsonObject ranked = rankStreamResults(result, {500, 7200});
        QList<int> positions;
        const QJsonArray streams =
            ranked.value(u"results"_s).toArray().at(0).toObject().value(u"streams"_s).toArray();
        for (const QJsonValue& value : streams) {
            const auto rank = readSourceRank(value.toObject().value(u"halo"_s));
            QVERIFY(rank.has_value());
            positions.append(rank->rank);
        }
        QCOMPARE(positions, (QList<int>{3, 2, 0, 1}));
    }

    void aRankIsTrustedOnlyWhenWellFormed() {
        QVERIFY(readSourceRank(QJsonObject{{u"rank"_s, 3}, {u"fit"_s, u"fits"_s}}).has_value());
        // An older server still sends the retired screen fit; the screen ranks nothing now.
        QCOMPARE(readSourceRank(QJsonObject{{u"rank"_s, 3}, {u"fit"_s, u"exceedsScreen"_s}}),
                 (std::optional<SourceRank>{SourceRank{3, SourceFit::Fits}}));
        QVERIFY(!readSourceRank(QJsonValue()).has_value());
        QVERIFY(!readSourceRank(QJsonObject{{u"rank"_s, -1}, {u"fit"_s, u"fits"_s}}).has_value());
        QVERIFY(!readSourceRank(QJsonObject{{u"rank"_s, 1.5}, {u"fit"_s, u"fits"_s}}).has_value());
        QVERIFY(!readSourceRank(QJsonObject{{u"rank"_s, 1}, {u"fit"_s, u"great"_s}}).has_value());
        QVERIFY(
            !readSourceRank(QJsonObject{{u"rank"_s, u"1"_s}, {u"fit"_s, u"fits"_s}}).has_value());
    }
};

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    int status = 0;
    {
        LanguagesTest test;
        status |= QTest::qExec(&test, argc, argv);
    }
    {
        NextVideoTest test;
        status |= QTest::qExec(&test, argc, argv);
    }
    {
        StatusVideoTest test;
        status |= QTest::qExec(&test, argc, argv);
    }
    {
        StreamInfoTest test;
        status |= QTest::qExec(&test, argc, argv);
    }
    {
        SearchResultsTest test;
        status |= QTest::qExec(&test, argc, argv);
    }
    {
        RankingTest test;
        status |= QTest::qExec(&test, argc, argv);
    }
    return status;
}

#include "tst_rules.moc"
