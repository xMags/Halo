#include "discord/PresencePolicy.h"

#include <QElapsedTimer>
#include <QTest>

using namespace halo::core::discord;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

PlaybackSnapshot snapshot() {
    PlaybackSnapshot state;
    state.fileSerial = 7;
    state.seekSerial = 2;
    state.positionSeconds = 120.0;
    state.durationSeconds = 3600.0;
    state.speed = 1.0;
    return state;
}

PresenceMedia media(const QString& title, const QString& show = {}, const QString& episode = {},
                    const QString& kind = {}, const QString& poster = {}) {
    return {title, show, episode, kind, poster};
}

const QString kPoster = u"https://images.example.com/posters/arrival.jpg"_s;

}  // namespace

class DiscordPolicyTest : public QObject {
    Q_OBJECT

private slots:
    void aPlayingMovieShowsTitleKindPosterAndAnAnchoredTimer() {
        const auto movie = buildActivity(media(u"Arrival"_s, u"Arrival"_s, {}, u"movie"_s, kPoster),
                                         snapshot(), 2000);
        QVERIFY(movie.has_value());
        QCOMPARE(movie->details, u"Arrival"_s);
        QCOMPARE(movie->state, u"Movie"_s);
        const QString json = serializeSetActivity(*movie, 42);
        QVERIFY2(json.contains(u"\"start\":1880"_s), qPrintable(json));
        QVERIFY2(json.contains(u"\"end\":5480"_s), qPrintable(json));
        QVERIFY2(json.contains(kPoster), qPrintable(json));
        QVERIFY2(json.contains(u"\"type\":3"_s), qPrintable(json));
    }

    void unsafePostersFallBackToTheHaloArtwork() {
        for (const QString& poster :
             {u"http://images.example.com/poster.jpg"_s,
              u"https://user:password@images.example.com/poster.jpg"_s,
              u"https://images.example.com/poster.jpg?token=secret"_s,
              u"https://images.example.com/poster.jpg#fragment"_s,
              u"https://127.0.0.1/poster.jpg"_s, u"https://192.168.1.2/poster.jpg"_s,
              u"https://10.0.0.5/poster.jpg"_s, u"https://[::1]/poster.jpg"_s,
              u"https://[fd00::1]/poster.jpg"_s, u"https://poster.local/poster.jpg"_s,
              u"https://nas.lan/poster.jpg"_s, u"file:///C:/poster.jpg"_s}) {
            const auto activity = buildActivity(
                media(u"Arrival"_s, u"Arrival"_s, {}, u"movie"_s, poster), snapshot(), 2000);
            QVERIFY(activity.has_value());
            QVERIFY2(activity->artworkUrl.isEmpty(),
                     qPrintable(poster + u" crossed the boundary"_s));
            QVERIFY2(serializeSetActivity(*activity, 42).contains(u"\"large_image\":\"halo\""_s),
                     qPrintable(poster));
        }
    }

    void anEpisodeShowsTheSeriesThenTagAndTitle() {
        const auto episode = buildActivity(
            media(u"The Ones Who Live"_s, u"The Walking Dead"_s, u"S01E06"_s, u"series"_s),
            snapshot(), 2000);
        QVERIFY(episode.has_value());
        QCOMPARE(episode->details, u"The Walking Dead"_s);
        QCOMPARE(episode->state, u"S01E06 \u00B7 The Ones Who Live"_s);
    }

    void pausedAndBufferingSaySoAndStopTheTimer() {
        PlaybackSnapshot state = snapshot();
        state.paused = true;
        const auto paused = buildActivity(media(u"Arrival"_s), state, 2000);
        QVERIFY(paused.has_value());
        QCOMPARE(paused->playback, PlaybackKind::Paused);
        const QString pausedJson = serializeSetActivity(*paused, 42);
        QVERIFY2(
            pausedJson.contains(u"Movie \u00B7 Paused"_s) && !pausedJson.contains(u"timestamps"_s),
            qPrintable(pausedJson));
        state.paused = false;
        state.buffering = true;
        const auto buffering = buildActivity(media(u"Arrival"_s), state, 2000);
        QVERIFY(buffering.has_value());
        const QString bufferingJson = serializeSetActivity(*buffering, 42);
        QVERIFY2(bufferingJson.contains(u"Buffering"_s) && !bufferingJson.contains(u"timestamps"_s),
                 qPrintable(bufferingJson));
    }

    void nothingShowsBeforeTheFileLoadsOrAfterItEnds() {
        PlaybackSnapshot state = snapshot();
        state.fileSerial = 0;
        QVERIFY(!buildActivity(media(u"Arrival"_s), state, 2000).has_value());
        state.fileSerial = 7;
        state.ended = true;
        QVERIFY(!buildActivity(media(u"Arrival"_s), state, 2000).has_value());
    }

    void textIsCleanedAndCutToDiscordsByteLimit() {
        const QString title = QString(60, u'x') + u'\n' + QString(60, QChar(0x00E9));
        const auto activity = buildActivity(media(title), snapshot(), 2000);
        QVERIFY(activity.has_value());
        QVERIFY(activity->details.toUtf8().size() <= kMaximumTextBytes);
        QVERIFY(!activity->details.contains(u'\n'));
        QVERIFY(serializeClearActivity(42).contains(u"\"activity\":null"_s));
    }

    // A title of any length is cut in one pass, whole characters only.
    void aVeryLongTitleIsCutQuickly() {
        QString title;
        for (int index = 0; index < 25'000; ++index) {
            title += u"ab"_s + QString::fromUcs4(U"\U0001F600");
        }
        QElapsedTimer clock;
        clock.start();
        const auto activity = buildActivity(media(title), snapshot(), 2000);
        QVERIFY(clock.elapsed() < 1000);
        QVERIFY(activity.has_value());
        const QByteArray bytes = activity->details.toUtf8();
        QVERIFY(bytes.size() <= kMaximumTextBytes);
        QVERIFY(bytes.size() > kMaximumTextBytes - 4);
        QVERIFY(title.startsWith(activity->details));
        QVERIFY(!activity->details.back().isHighSurrogate());
    }

    void aRefusedPosterRetriesWithTheHaloArtworkThenWithoutAny() {
        const auto activity =
            buildActivity(media(u"Arrival"_s, {}, {}, {}, kPoster), snapshot(), 2000);
        QVERIFY(activity.has_value());
        const QString first = withFallbackArtwork(serializeSetActivity(*activity, 42), 42);
        QVERIFY(first.contains(u"\"large_image\":\"halo\""_s) &&
                first.contains(u"\"large_text\":\"Halo\""_s));
        const QString second = withFallbackArtwork(first, 42);
        QVERIFY2(!second.isEmpty() && !second.contains(u"assets"_s), qPrintable(second));
    }

    void anUnchangedActivityLooksTheSame() {
        const auto a = buildActivity(media(u"Arrival"_s), snapshot(), 2000);
        const auto b = buildActivity(media(u"Arrival"_s), snapshot(), 2010);
        QVERIFY(a->sameIdentity(*b));
        PlaybackSnapshot sought = snapshot();
        sought.seekSerial = 3;
        QVERIFY(!a->sameIdentity(*buildActivity(media(u"Arrival"_s), sought, 2010)));
    }
};

QTEST_MAIN(DiscordPolicyTest)
#include "tst_discord_policy.moc"
