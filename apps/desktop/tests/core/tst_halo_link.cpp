#include "links/HaloLink.h"

#include <QTest>

using halo::core::HaloLink;
using halo::core::kLongestHaloLink;
using halo::core::readHaloLink;
using halo::core::servesFile;
using Qt::Literals::StringLiterals::operator""_s;

class HaloLinkTest : public QObject {
    Q_OBJECT

private slots:
    void aTitleOpens() {
        const HaloLink film{HaloLink::Action::Open, u"movie"_s, u"tt0111161"_s, {}, {}};
        QCOMPARE(readHaloLink(u"halo://open/movie/tt0111161"_s), film);
        // What an open link says about a video is not read.
        QCOMPARE(readHaloLink(u"halo://open/movie/tt0111161?video=x&file=y"_s), film);
    }

    void aFilmPlaysItself() {
        const HaloLink film{HaloLink::Action::Play, u"movie"_s, u"lms:Ab12Cd34"_s,
                            u"lms:Ab12Cd34"_s, u"Q1w2E3r4T5y6U7i8"_s};
        QCOMPARE(readHaloLink(u"halo://play/movie/lms:Ab12Cd34?file=Q1w2E3r4T5y6U7i8"_s), film);
    }

    void anEpisodeNamesItsVideo() {
        const HaloLink episode{
            HaloLink::Action::Play, u"series"_s, u"tt0944947"_s, u"tt0944947:1:2"_s, {}};
        QCOMPARE(readHaloLink(u"halo://play/series/tt0944947?video=tt0944947:1:2"_s), episode);
        QCOMPARE(readHaloLink(u"halo://play/series/tt0944947?video=tt0944947%3A1%3A2"_s), episode);
        QVERIFY(!readHaloLink(u"halo://play/series/tt0944947"_s));
    }

    void anythingElseIsRefused_data() {
        QTest::addColumn<QString>("text");
        QTest::newRow("nothing") << QString();
        QTest::newRow("words") << u"tt0111161"_s;
        QTest::newRow("another scheme") << u"https://open/movie/tt0111161"_s;
        QTest::newRow("another action") << u"halo://install/movie/tt0111161"_s;
        QTest::newRow("another type") << u"halo://open/channel/tt0111161"_s;
        QTest::newRow("no title") << u"halo://open/movie"_s;
        QTest::newRow("more than a title") << u"halo://open/movie/tt1/tt2"_s;
        QTest::newRow("a path for an id") << u"halo://open/movie/..%2F..%2Fsecret"_s;
        QTest::newRow("an address for a file")
            << u"halo://play/movie/tt1?file=https://bad.test/a.mkv"_s;
        QTest::newRow("a file too short to tell apart") << u"halo://play/movie/tt1?file=media"_s;
        QTest::newRow("a break in the id") << u"halo://open/movie/tt1%0A"_s;
        QTest::newRow("too long") << u"halo://open/movie/tt1?x="_s +
                                         QString(kLongestHaloLink, u'a');
    }

    void anythingElseIsRefused() {
        QFETCH(const QString, text);
        QVERIFY(!readHaloLink(text));
    }

    void aSourceIsKnownByItsFile() {
        const QString file = u"Q1w2E3r4T5y6U7i8"_s;
        QVERIFY(
            servesFile(u"http://nas.test:4810/media/f/Q1w2E3r4T5y6U7i8/token/Film.mkv"_s, file));
        QVERIFY(
            !servesFile(u"http://nas.test:4810/media/f/another0another0/token/Film.mkv"_s, file));
        QVERIFY(!servesFile(u"http://nas.test/a.mkv?f=Q1w2E3r4T5y6U7i8"_s, file));
        QVERIFY(!servesFile(u"http://nas.test//a.mkv"_s, {}));
    }
};

QTEST_GUILESS_MAIN(HaloLinkTest)
#include "tst_halo_link.moc"
