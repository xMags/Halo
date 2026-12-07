#include "art/ArtworkUrl.h"

#include <QTest>

using Qt::Literals::StringLiterals::operator""_s;

class ArtworkUrlTest : public QObject {
    Q_OBJECT

private slots:
    void tmdbOriginalBecomesASizedCopy() {
        QCOMPARE(halo::core::cardArtworkUrl(u"https://image.tmdb.org/t/p/original/abc.jpg"_s),
                 u"https://image.tmdb.org/t/p/w500/abc.jpg"_s);
        QCOMPARE(halo::core::cardArtworkUrl(u"https://image.tmdb.org/t/p/original/abc.jpg"_s, 780),
                 u"https://image.tmdb.org/t/p/w780/abc.jpg"_s);
    }

    void tmdbWidthsBecomeTheSmallestThatCoversTheCard() {
        // Too small for the card: the next size up.
        QCOMPARE(halo::core::cardArtworkUrl(u"https://image.tmdb.org/t/p/w342/abc.jpg"_s, 400),
                 u"https://image.tmdb.org/t/p/w500/abc.jpg"_s);
        // Larger than needed: the smaller copy.
        QCOMPARE(halo::core::cardArtworkUrl(u"https://image.tmdb.org/t/p/w780/abc.jpg"_s, 280),
                 u"https://image.tmdb.org/t/p/w300/abc.jpg"_s);
        // Wider than any: the largest there is.
        QCOMPARE(halo::core::cardArtworkUrl(u"https://image.tmdb.org/t/p/w300/abc.jpg"_s, 2000),
                 u"https://image.tmdb.org/t/p/w1280/abc.jpg"_s);
    }

    void metahubPostersFollowTheCard() {
        QCOMPARE(halo::core::cardArtworkUrl(u"https://images.metahub.space/poster/small/tt1/img"_s, 384),
                 u"https://images.metahub.space/poster/medium/tt1/img"_s);
        QCOMPARE(halo::core::cardArtworkUrl(u"https://live.metahub.space/poster/small/tt1/img"_s, 640),
                 u"https://live.metahub.space/poster/large/tt1/img"_s);
        QCOMPARE(halo::core::cardArtworkUrl(u"https://images.metahub.space/poster/large/tt1/img"_s, 256),
                 u"https://images.metahub.space/poster/small/tt1/img"_s);
    }

    void otherUrlsAreLeftAlone_data() {
        QTest::addColumn<QString>("url");
        QTest::newRow("a tmdb size that is not a width")
            << u"https://image.tmdb.org/t/p/w276_and_h350_face/abc.jpg"_s;
        QTest::newRow("plain http tmdb") << u"http://image.tmdb.org/t/p/original/abc.jpg"_s;
        QTest::newRow("another host") << u"https://example.org/t/p/original/abc.jpg"_s;
        QTest::newRow("metahub background") << u"https://images.metahub.space/background/medium/tt1/img"_s;
        QTest::newRow("metahub logo") << u"https://images.metahub.space/logo/medium/tt1/img"_s;
        QTest::newRow("empty") << QString();
    }

    void otherUrlsAreLeftAlone() {
        QFETCH(QString, url);
        QCOMPARE(halo::core::cardArtworkUrl(url, 400), url);
    }

    void logosAskTmdbForASizedCopy() {
        QCOMPARE(halo::core::logoArtworkUrl(u"https://image.tmdb.org/t/p/original/dGMb0.png"_s),
                 u"https://image.tmdb.org/t/p/w780/dGMb0.png"_s);
        // A size the add-on chose, and anything not on TMDB, stay as given.
        for (const QString& url : {u"https://image.tmdb.org/t/p/w500/dGMb0.png"_s,
                                   u"https://images.metahub.space/logo/medium/tt0903747/img"_s,
                                   u"https://example.com/t/p/original/a.png"_s,
                                   u"http://image.tmdb.org/t/p/original/a.png"_s, QString()}) {
            QCOMPARE(halo::core::logoArtworkUrl(url), url);
        }
    }

    void metahubKnowsOnlyBareImdbIds() {
        QCOMPARE(halo::core::metahubPosterUrl(u"tt0903747"_s),
                 u"https://images.metahub.space/poster/medium/tt0903747/img"_s);
        QCOMPARE(halo::core::metahubLogoUrl(u"tt0903747"_s),
                 u"https://images.metahub.space/logo/medium/tt0903747/img"_s);
        for (const QString& id :
             {QString(), u"tt"_s, u"tt0903747:1:2"_s, u"tmdb:1396"_s, u"xtt123"_s, u"tt12a"_s}) {
            QVERIFY2(halo::core::metahubPosterUrl(id).isEmpty(), qPrintable(id));
            QVERIFY2(halo::core::metahubLogoUrl(id).isEmpty(), qPrintable(id));
        }
    }
};

QTEST_APPLESS_MAIN(ArtworkUrlTest)
#include "tst_artwork_url.moc"
