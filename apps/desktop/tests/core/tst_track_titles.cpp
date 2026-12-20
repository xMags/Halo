#include "subtitles/TrackTitles.h"

#include <QTest>

using halo::core::cleanTrackTitle;
using Qt::Literals::StringLiterals::operator""_s;

class TrackTitlesTest : public QObject {
    Q_OBJECT

private slots:
    void cleans_data() {
        QTest::addColumn<QString>("title");
        QTest::addColumn<QString>("shown");

        QTest::newRow("site before brackets")
            << u"www.1TamilMV.de - [DD+5.1 ATMOS - 640Kbps]"_s << u"DD+5.1 ATMOS - 640Kbps"_s;
        QTest::newRow("site before stereo")
            << u"www.1TamilMV.de - [AAC 2.0 - 64Kbps]"_s << u"AAC 2.0 - 64Kbps"_s;
        QTest::newRow("site after a name") << u"Hindi | www.example.com"_s << u"Hindi"_s;
        QTest::newRow("site in brackets after a name")
            << u"English [example.org]"_s << u"English"_s;
        QTest::newRow("address with a path")
            << u"https://example.net/releases - Commentary"_s << u"Commentary"_s;
        QTest::newRow("only a site") << u"www.example.to"_s << QString();
        QTest::newRow("site with no www") << u"ExampleHD.xyz - Tamil"_s << u"Tamil"_s;

        // Untouched: no address in them.
        QTest::newRow("codec with dots") << u"Dolby.Digital 5.1"_s << u"Dolby.Digital 5.1"_s;
        QTest::newRow("plus and dots") << u"DD+5.1 [640 kbps]"_s << u"DD+5.1 [640 kbps]"_s;
        QTest::newRow("plain name") << u"Director's commentary"_s << u"Director's commentary"_s;
        QTest::newRow("brackets kept without an address") << u"[Forced]"_s << u"[Forced]"_s;
        QTest::newRow("empty") << QString() << QString();
    }

    void cleans() {
        QFETCH(QString, title);
        QFETCH(QString, shown);
        QCOMPARE(cleanTrackTitle(title), shown);
    }

    void twoBracketedPartsStayApart() {
        QCOMPARE(cleanTrackTitle(u"www.example.de [Tamil] [DD 5.1]"_s), u"[Tamil] [DD 5.1]"_s);
    }
};

QTEST_GUILESS_MAIN(TrackTitlesTest)
#include "tst_track_titles.moc"
