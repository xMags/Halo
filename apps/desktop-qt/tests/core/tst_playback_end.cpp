#include "mpv/PlaybackEnd.h"

#include <QTest>

using halo::mpv::playedToTheEnd;

class PlaybackEndTest : public QObject {
    Q_OBJECT

private slots:
    void onlyAnEndNearTheStatedLengthIsTheEnd() {
        // Played out, or stopped a little short of a length the container overstates.
        QVERIFY(playedToTheEnd(3600.0, 3600.0));
        QVERIFY(playedToTheEnd(3592.5, 3600.0));
        // A connection that died mid-file (measured: libmpv sets eof-reached
        // at 18 s of a 60 s file whose stream was cut there).
        QVERIFY(!playedToTheEnd(18.0, 60.0));
        QVERIFY(!playedToTheEnd(3400.0, 3600.0));
        // A long file may overstate by more: two hours that end 90 s short
        // still played out; an episode 30 s short did not.
        QVERIFY(playedToTheEnd(7110.0, 7200.0));
        QVERIFY(!playedToTheEnd(7000.0, 7200.0));
        QVERIFY(!playedToTheEnd(1290.0, 1320.0));
        // A length never learned: playing out is the only way to end.
        QVERIFY(playedToTheEnd(42.0, 0.0));
    }
};

QTEST_GUILESS_MAIN(PlaybackEndTest)
#include "tst_playback_end.moc"
