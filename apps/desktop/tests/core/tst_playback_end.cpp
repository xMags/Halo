#include "mpv/PlaybackEnd.h"

#include <QTest>

using halo::mpv::FileEnd;
using halo::mpv::fileEnd;
using halo::mpv::playedToTheEnd;
using halo::mpv::resumeConfirmed;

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

    // A saved point can lie past this copy's end: another copy was longer,
    // or its length was not known when the point was sought. Ending there
    // is not watching it.
    void anEndRightAfterAResumeIsNotWatching() {
        // Length never learned: the seek lands at the end at once.
        QCOMPARE(fileEnd(1800.0, 0.0, true), FileEnd::PastTheEnd);
        // Length learned in between: the end is near it.
        QCOMPARE(fileEnd(1500.0, 1500.0, true), FileEnd::PastTheEnd);
        // A cut far from the end is still a cut.
        QCOMPARE(fileEnd(600.0, 3600.0, true), FileEnd::StoppedShort);
        // Once playback moved on from the point, the end is the end.
        QCOMPARE(fileEnd(3600.0, 3600.0, false), FileEnd::PlayedOut);
        QCOMPARE(fileEnd(42.0, 0.0, false), FileEnd::PlayedOut);
        QVERIFY(!resumeConfirmed(1200.0, 1200.0));
        QVERIFY(!resumeConfirmed(1201.0, 1200.0));
        QVERIFY(resumeConfirmed(1202.0, 1200.0));
    }
};

QTEST_GUILESS_MAIN(PlaybackEndTest)
#include "tst_playback_end.moc"
