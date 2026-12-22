#include "PlaybackRulesRig.h"
#include "models/PlaybackSession.h"
#include "mpv/MpvPlayer.h"

#include <QTest>

#include <clocale>
#include <memory>

using halo::app::PlaybackSession;
using halo::testing::Rig;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

/// Nothing listens there, so a link to it fails at once.
const QString kDeadPlayLinks = u"http://127.0.0.1:9/play/"_s;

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
};

QTEST_GUILESS_MAIN(PlaybackSessionTest)
#include "tst_playback_session.moc"
