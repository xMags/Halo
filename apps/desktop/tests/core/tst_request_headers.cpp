#include "rules/RequestHeaders.h"

#include <QJsonObject>
#include <QTest>

using namespace halo::core;
using Qt::Literals::StringLiterals::operator""_s;

class RequestHeadersTest : public QObject {
    Q_OBJECT

private slots:
    void plainHeadersPassAndAreLines() {
        const QJsonObject raw{{u"Referer"_s, u"https://site.example/"_s},
                              {u"X-Token"_s, u"a,b,c"_s}};
        const QStringList lines = headerLines(raw);
        QCOMPARE(lines.size(), 2);
        QVERIFY(lines.contains(u"Referer: https://site.example/"_s));
        // A value keeps its commas: one list item each.
        QVERIFY(lines.contains(u"X-Token: a,b,c"_s));
    }

    void namesThatAreNotTokensAreDropped() {
        const QJsonObject raw{{u"Bad Name"_s, u"x"_s},
                              {u"Bad:Name"_s, u"x"_s},
                              {u""_s, u"x"_s},
                              {u"Good-Name"_s, u"x"_s}};
        QCOMPARE(headerLines(raw), QStringList{u"Good-Name: x"_s});
    }

    // A name ending in a line break is no token: it would end its line early.
    void aNameEndingInALineBreakIsDropped() {
        const QJsonObject raw{{u"X-Evil\n"_s, u"x"_s}, {u"X-Good"_s, u"y"_s}};
        QCOMPARE(headerLines(raw), QStringList{u"X-Good: y"_s});
    }

    void valuesThatBreakOutOfTheirLineAreDropped() {
        const QJsonObject raw{{u"A"_s, u"x\r\nInjected: 1"_s},
                              {u"B"_s, u"x\ny"_s},
                              {u"C"_s, QString(u"x") + QChar(u'\0') + u"y"_s},
                              {u"D"_s, u"fine"_s}};
        QCOMPARE(headerLines(raw), QStringList{u"D: fine"_s});
    }

    void headersThePlayerOrTheConnectionOwnAreNeverTaken() {
        const QJsonObject raw{{u"Range"_s, u"bytes=0-"_s},
                              {u"HOST"_s, u"evil.example"_s},
                              {u"Content-Length"_s, u"1"_s},
                              {u"Connection"_s, u"close"_s},
                              {u"Transfer-Encoding"_s, u"chunked"_s},
                              {u"Accept-Encoding"_s, u"gzip"_s},
                              {u"User-Agent"_s, u"x"_s}};
        QCOMPARE(headerLines(raw), QStringList{u"User-Agent: x"_s});
    }

    void nonStringAndOversizedValuesAreDropped() {
        const QJsonObject raw{
            {u"N"_s, 5}, {u"Long"_s, QString(5000, u'a')}, {u"Ok"_s, QString(4096, u'a')}};
        const QList<QPair<QString, QString>> kept = playbackHeaders(raw);
        QCOMPARE(kept.size(), 1);
        QCOMPARE(kept.first().first, u"Ok"_s);
    }

    void linesBecomePairsAtTheFirstColon() {
        const auto pairs = headersFromLines({u"Referer: https://a.example/x?y=1"_s,
                                             u"X-Token: a: b"_s, u"no colon"_s, u": empty"_s});
        QCOMPARE(pairs.size(), 2);
        QCOMPARE(pairs[0].first, QByteArray("Referer"));
        QCOMPARE(pairs[0].second, QByteArray("https://a.example/x?y=1"));
        QCOMPARE(pairs[1].second, QByteArray("a: b"));
    }

    void atMostSixtyFourHeadersAreLookedAt() {
        QJsonObject raw;
        for (int index = 0; index < 100; ++index) {
            raw.insert(u"H%1"_s.arg(index, 3, 10, QChar(u'0')), u"v"_s);
        }
        QCOMPARE(playbackHeaders(raw).size(), 64);
    }
};

QTEST_MAIN(RequestHeadersTest)
#include "tst_request_headers.moc"
