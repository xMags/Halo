#include "PlaybackRulesRig.h"
#include "models/NextEpisode.h"
#include "models/PlaybackSession.h"
#include "models/SourcesModel.h"
#include "mpv/MpvPlayer.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <clocale>
#include <memory>

using halo::app::NextEpisode;
using halo::app::PlaybackSession;
using halo::app::SourcesModel;
using halo::testing::elsewhere;
using halo::testing::kLink;
using halo::testing::kServer;
using halo::testing::Rig;
using halo::testing::streamsUrl;
using halo::testing::usedUp;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

/// Nothing listens there, so a link to it fails at once.
const QString kDeadPlayLinks = u"http://127.0.0.1:9/play/"_s;
constexpr int kEpisodeSeconds = 30;

/// A silent mono 8 kHz WAV: a seekable file of known length.
QByteArray silence(int seconds) {
    constexpr quint32 kRate = 8000;
    const quint32 dataBytes = kRate * 2U * static_cast<quint32>(seconds);
    QByteArray wav;
    const auto append = [&wav](quint32 value, int bytes) {
        for (int index = 0; index < bytes; ++index) {
            wav.append(static_cast<char>((value >> (8 * index)) & 0xFFU));
        }
    };
    wav.append("RIFF");
    append(36U + dataBytes, 4);
    wav.append("WAVEfmt ");
    append(16, 4);
    append(1, 2);  // PCM
    append(1, 2);  // mono
    append(kRate, 4);
    append(kRate * 2U, 4);
    append(2, 2);
    append(16, 2);
    wav.append("data");
    append(dataBytes, 4);
    wav.append(QByteArray(static_cast<qsizetype>(dataBytes), '\0'));
    return wav;
}

}  // namespace

/// Playback over a real player, on a server with rules about it.
class PlaybackSessionTest : public QObject {
    Q_OBJECT

private:
    std::unique_ptr<halo::mpv::MpvPlayer> player_;

private slots:
    void initTestCase() {
        // libmpv refuses to start unless numbers are read the C way.
        std::setlocale(LC_NUMERIC, "C");
    }

    void init() {
        player_ = std::make_unique<halo::mpv::MpvPlayer>([] { return false; });
        QVERIFY2(player_->available(), qPrintable(player_->errorText()));
        QVERIFY(player_->setPropertyString("ao", "null"));
    }

    void cleanup() { player_.reset(); }

    // Else a PC left on an error card would hold the account's place for good.
    void aCardInPlaceOfTheVideoIsNotReportedAsPlaying() {
        Rig rig(true, kDeadPlayLinks);
        QVERIFY(rig.ready());
        rig.allows({{u"allowed"_s, true}, {u"reportEverySeconds"_s, 5}});
        PlaybackSession playback(rig.data, *player_, [] { return QStringList(); }, {});
        QVERIFY(!playback.resting());
        playback.start({{u"type"_s, u"movie"_s},
                        {u"videoId"_s, u"tt1"_s},
                        {u"itemId"_s, u"movie:tt1"_s}},
                       {{u"url"_s, kDeadPlayLinks + u"abc/Film.mkv"_s}});
        QTRY_VERIFY_WITH_TIMEOUT(!player_->playbackError().isEmpty(), 10000);
        QVERIFY(!player_->paused());
        QVERIFY(playback.resting());
        QTRY_VERIFY_WITH_TIMEOUT(rig.reports().size() >= 2, 8000);
        QCOMPARE(rig.reports().last().value(u"state"_s).toString(), u"paused"_s);
    }

    void aScreenTakenOverBeforeItsVideoOpensStaysStopped() {
        Rig rig;
        QVERIFY(rig.ready());
        rig.allows({{u"allowed"_s, true}, {u"reportEverySeconds"_s, 5}});
        rig.transport->hang(kLink);
        PlaybackSession playback(rig.data, *player_, [] { return QStringList(); }, {});
        QSignalSpy opened(&playback, &PlaybackSession::opened);
        playback.start({{u"videoId"_s, u"tt1"_s}, {u"itemId"_s, u"movie:tt1"_s}},
                       {{u"url"_s, kLink}});
        QTRY_VERIFY(rig.transport->calls.contains(kLink));

        // The link is still being looked at when another screen starts.
        rig.allows({{u"allowed"_s, false}, {u"notice"_s, elsewhere()}});
        player_->setPaused(true);
        QTRY_VERIFY(!playback.refusal().isEmpty());
        rig.transport->answerHung({});
        QTest::qWait(100);
        QCOMPARE(opened.size(), 0);
        QVERIFY(playback.active());
    }

    void aRefusalTakesThePlaceOfTheCardBeforeIt() {
        const QString slate = u"https://slate.elfhosted.com/downloading.mp4"_s;
        Rig rig;
        QVERIFY(rig.ready());
        rig.allows({{u"allowed"_s, true}, {u"reportEverySeconds"_s, 5}});
        // The clip that says "not ready" is on a host of its own.
        rig.transport->redirect(kLink, slate);
        rig.transport->text(slate, "x", 206);
        PlaybackSession playback(rig.data, *player_, [] { return QStringList(); }, {});
        QSignalSpy opened(&playback, &PlaybackSession::opened);
        playback.start({{u"videoId"_s, u"tt1"_s}, {u"itemId"_s, u"movie:tt1"_s}},
                       {{u"url"_s, kLink}});
        QTRY_VERIFY(!playback.notReady().isEmpty());
        QCOMPARE(opened.size(), 0);

        rig.allows({{u"allowed"_s, false}, {u"notice"_s, elsewhere()}});
        player_->setPaused(true);
        QTRY_VERIFY(!playback.refusal().isEmpty());
        QVERIFY(playback.notReady().isEmpty());
    }

    void aFailedVideoLeavesNoErrorOverTheNextOne() {
        Rig rig(true, kDeadPlayLinks);
        QVERIFY(rig.ready());
        rig.allows({{u"allowed"_s, true}});
        PlaybackSession playback(rig.data, *player_, [] { return QStringList(); }, {});
        const QVariantMap subject{{u"videoId"_s, u"tt1"_s}, {u"itemId"_s, u"movie:tt1"_s}};
        playback.start(subject, {{u"url"_s, kDeadPlayLinks + u"abc/Film.mkv"_s}});
        QTRY_VERIFY_WITH_TIMEOUT(!player_->playbackError().isEmpty(), 10000);

        // The next one waits for the server's answer before it opens.
        playback.start(subject, {{u"url"_s, kDeadPlayLinks + u"def/Film.mkv"_s}});
        QVERIFY(player_->playbackError().isEmpty());
    }

    // Else the account's other screens wait for this one to be given up on.
    void closingTheAppGivesUpTheScreen() {
        Rig rig;
        QVERIFY(rig.ready());
        rig.allows({{u"allowed"_s, true}});
        rig.transport->hang(kLink);
        PlaybackSession playback(rig.data, *player_, [] { return QStringList(); }, {});
        playback.start({{u"videoId"_s, u"tt1"_s}, {u"itemId"_s, u"movie:tt1"_s}},
                       {{u"url"_s, kLink}});
        QTRY_VERIFY(rig.transport->calls.contains(kLink));
        playback.prepareToClose();
        QTRY_COMPARE(rig.reports().last().value(u"state"_s).toString(), u"stopped"_s);
    }

    void aNextEpisodeThatIsHeldBackLeavesThisOnePlaying() {
        QTemporaryDir downloads;
        QFile episode(downloads.filePath(u"episode.wav"_s));
        QVERIFY(episode.open(QIODevice::WriteOnly));
        episode.write(silence(kEpisodeSeconds));
        episode.close();

        Rig rig;
        QVERIFY(rig.ready());
        rig.transport->json(
            kServer + u"/next-episode?type=series&metaId=tt1&videoId=tt1%3A1%3A1"_s,
            {{u"video"_s,
              QJsonObject{{u"id"_s, u"tt1:1:2"_s}, {u"season"_s, 1}, {u"episode"_s, 2}}}});
        rig.transport->json(streamsUrl(u"tt1:1:2"_s, u"series"_s), {{u"notice"_s, usedUp()}},
                            403);
        const QString root = QDir(downloads.path()).canonicalPath();
        PlaybackSession playback(rig.data, *player_, [root] { return QStringList{root}; }, {});
        SourcesModel sources(rig.data, rig.prefs);
        NextEpisode next(rig.data, playback, sources, *player_, {});
        QSignalSpy heldBack(&next, &NextEpisode::heldBack);
        playback.start({{u"type"_s, u"series"_s},
                        {u"videoId"_s, u"tt1:1:1"_s},
                        {u"itemId"_s, u"series:tt1"_s}},
                       {{u"url"_s, root + u"/episode.wav"_s}});
        QTRY_VERIFY(next.available());
        QTRY_VERIFY(player_->position() > 0.2);

        // Asked for early: said in passing, nothing stands over the picture.
        next.playNow();
        QTRY_COMPARE(heldBack.size(), 1);
        QCOMPARE(heldBack.first().first().toMap().value(u"title"_s).toString(), u"All used"_s);
        QVERIFY(next.notice().isEmpty());
        QVERIFY(playback.active());
        QVERIFY(!player_->paused());

        // At the end nothing plays any more, so the reason stays.
        player_->seekAbsolute(kEpisodeSeconds - 0.5);
        QTRY_VERIFY_WITH_TIMEOUT(next.counting(), 10000);
        next.playNow();
        QTRY_COMPARE(next.notice().value(u"title"_s).toString(), u"All used"_s);
        QCOMPARE(heldBack.size(), 1);
        player_->seekAbsolute(1.0);
        QTRY_VERIFY(next.notice().isEmpty());
    }

    // Even where the server holds its streams back: a download needs none.
    void aDownloadedNextEpisodePlaysFromItsFile() {
        QTemporaryDir downloads;
        const QString root = QDir(downloads.path()).canonicalPath();
        const QString first = root + u"/first.wav"_s;
        const QString second = root + u"/second.wav"_s;
        for (const QString& path : {first, second}) {
            QFile episode(path);
            QVERIFY(episode.open(QIODevice::WriteOnly));
            episode.write(silence(kEpisodeSeconds));
        }

        Rig rig;
        QVERIFY(rig.ready());
        rig.transport->json(
            kServer + u"/next-episode?type=series&metaId=tt1&videoId=tt1%3A1%3A1"_s,
            {{u"video"_s,
              QJsonObject{{u"id"_s, u"tt1:1:2"_s}, {u"season"_s, 1}, {u"episode"_s, 2}}},
             {u"notice"_s, usedUp()}});
        const QString streams = streamsUrl(u"tt1:1:2"_s, u"series"_s);
        rig.transport->json(streams, {{u"notice"_s, usedUp()}}, 403);
        PlaybackSession playback(rig.data, *player_, [root] { return QStringList{root}; }, {});
        SourcesModel sources(rig.data, rig.prefs);
        NextEpisode next(rig.data, playback, sources, *player_, [second](const QString& videoId) {
            return videoId == u"tt1:1:2"_s ? QVariantMap{{u"url"_s, second}} : QVariantMap();
        });
        QSignalSpy opened(&playback, &PlaybackSession::opened);
        playback.start({{u"type"_s, u"series"_s},
                        {u"videoId"_s, u"tt1:1:1"_s},
                        {u"itemId"_s, u"series:tt1"_s}},
                       {{u"url"_s, first}});
        QTRY_VERIFY(next.available());
        QTRY_VERIFY(player_->position() > 0.2);

        player_->seekAbsolute(kEpisodeSeconds - 0.5);
        QTRY_VERIFY_WITH_TIMEOUT(next.counting(), 10000);
        next.playNow();
        QCOMPARE(opened.size(), 2);
        QCOMPARE(opened.last().at(1).toString(), u"tt1:1:2"_s);
        QCOMPARE(opened.last().at(2).toString(), second);
        QCOMPARE(playback.subject().value(u"episodeLabel"_s).toString(), u"S01E02"_s);
        QVERIFY(!rig.transport->calls.contains(streams));
    }
};

QTEST_GUILESS_MAIN(PlaybackSessionTest)
#include "tst_playback_session.moc"
