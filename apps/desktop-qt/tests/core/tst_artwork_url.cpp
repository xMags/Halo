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

    void otherUrlsAreLeftAlone_data() {
        QTest::addColumn<QString>("url");
        QTest::newRow("sized tmdb") << u"https://image.tmdb.org/t/p/w342/abc.jpg"_s;
        QTest::newRow("plain http tmdb") << u"http://image.tmdb.org/t/p/original/abc.jpg"_s;
        QTest::newRow("another host") << u"https://example.org/t/p/original/abc.jpg"_s;
        QTest::newRow("original later in the path")
            << u"https://image.tmdb.org/t/p/w500/original/abc.jpg"_s;
        QTest::newRow("empty") << QString();
    }

    void otherUrlsAreLeftAlone() {
        QFETCH(QString, url);
        QCOMPARE(halo::core::cardArtworkUrl(url), url);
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
