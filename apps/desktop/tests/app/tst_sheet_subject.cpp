#include "models/SheetSubject.h"

#include <QJsonArray>
#include <QTest>

using halo::app::completeSheetSubject;
using halo::app::sheetSubjectIncomplete;
using Qt::Literals::StringLiterals::operator""_s;

class SheetSubjectTest : public QObject {
    Q_OBJECT

private slots:
    // As History and Continue open the sheet: the show's name and the video.
    void anEpisodeOpenedByItsIdGetsItsDetails() {
        const QVariantMap thin{{u"type"_s, u"series"_s},
                               {u"videoId"_s, u"tt1:1:2"_s},
                               {u"metaId"_s, u"tt1"_s},
                               {u"title"_s, u"Loki"_s}};
        QVERIFY(sheetSubjectIncomplete(thin));
        const QJsonObject meta{
            {u"name"_s, u"Loki"_s},
            {u"poster"_s, u"https://img.test/loki.jpg"_s},
            {u"runtime"_s, u"52 min"_s},
            {u"videos"_s,
             QJsonArray{QJsonObject{{u"id"_s, u"tt1:1:1"_s}, {u"title"_s, u"Glorious Purpose"_s},
                                    {u"season"_s, 1}, {u"episode"_s, 1}},
                        QJsonObject{{u"id"_s, u"tt1:1:2"_s}, {u"title"_s, u"The Variant"_s},
                                    {u"season"_s, 1}, {u"episode"_s, 2}}}}};
        const QVariantMap full = completeSheetSubject(thin, meta);
        QCOMPARE(full.value(u"title"_s).toString(), u"The Variant"_s);
        QCOMPARE(full.value(u"showName"_s).toString(), u"Loki"_s);
        QCOMPARE(full.value(u"episodeLabel"_s).toString(), u"S01E02"_s);
        QCOMPARE(full.value(u"poster"_s).toString(), u"https://img.test/loki.jpg"_s);
        QCOMPARE(full.value(u"runtimeMinutes"_s).toInt(), 52);
        QCOMPARE(full.value(u"videoId"_s).toString(), u"tt1:1:2"_s);
        QVERIFY(!sheetSubjectIncomplete(full));
    }

    // A meta that says nothing leaves the subject as it was.
    void anEmptyMetaChangesNothing() {
        const QVariantMap subject{{u"type"_s, u"movie"_s},
                                  {u"videoId"_s, u"tt9"_s},
                                  {u"title"_s, u"X"_s},
                                  {u"runtimeMinutes"_s, 90}};
        QCOMPARE(completeSheetSubject(subject, {}), subject);
    }
};

QTEST_GUILESS_MAIN(SheetSubjectTest)
#include "tst_sheet_subject.moc"
