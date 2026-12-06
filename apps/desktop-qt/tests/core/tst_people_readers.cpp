#include "people/PeopleReaders.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QTest>

using halo::core::kMaximumCredits;
using halo::core::kMaximumPeople;
using halo::core::readPeopleSearch;
using halo::core::readPerson;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

const QString kPhoto = u"https://image.tmdb.org/t/p/w185/abc.jpg"_s;

QJsonObject person(int tmdbId, const QString& name) {
    return {{u"tmdbId"_s, tmdbId}, {u"name"_s, name}};
}

QJsonObject creditOf(const QString& imdbId, const QJsonArray& roles = {u"cast"_s}) {
    return {{u"type"_s, u"movie"_s}, {u"imdbId"_s, imdbId}, {u"name"_s, u"A film"_s},
            {u"roles"_s, roles}};
}

}  // namespace

/// The readers of `packages/core/src/people/readers.ts`, case for case where
/// they bound, clean or refuse what a server sends.
class PeopleReadersTest : public QObject {
    Q_OBJECT

private slots:
    void aSearchKeepsEightPeopleEachOnce() {
        QJsonArray people;
        people.append(person(1, u"Ana"_s));
        people.append(person(1, u"Ana again"_s));
        for (int id = 2; id <= 12; ++id) {
            people.append(person(id, u"Person %1"_s.arg(id)));
        }
        const auto search = readPeopleSearch({{u"people"_s, people}});
        QCOMPARE(search.people.size(), kMaximumPeople);
        QCOMPARE(search.people.first().name, u"Ana"_s);
        QCOMPARE(search.people.at(1).tmdbId, 2);
    }

    void aPersonIsCleanedAndBounded() {
        QJsonObject row = person(7, u"  Ana\x07Lu  "_s);
        row.insert(u"knownFor"_s, u"Sound"_s);
        row.insert(u"photo"_s, u"https://evil.example/p.jpg"_s);
        row.insert(u"knownForTitles"_s, QJsonArray{u"A"_s, u"B"_s, 5, u"C"_s, u"D"_s});
        QJsonArray people{row, person(8, QString(201, u'x')), person(9, u""_s),
                          QJsonObject{{u"tmdbId"_s, 1.5}, {u"name"_s, u"Half"_s}}};
        const auto search = readPeopleSearch({{u"people"_s, people}});
        QCOMPARE(search.people.size(), 1);
        const auto& kept = search.people.first();
        QCOMPARE(kept.name, u"Ana Lu"_s);
        // Only the three departments the page knows.
        QVERIFY(kept.knownFor.isEmpty());
        QVERIFY(!kept.photo.has_value());
        QCOMPARE(kept.knownForTitles, (QStringList{u"A"_s, u"B"_s, u"C"_s}));
    }

    void aCorrectionCountsOnlyWhenItNamesSomeoneListed() {
        const QJsonArray people{person(1, u"Keanu Reeves"_s)};
        QCOMPARE(readPeopleSearch({{u"people"_s, people}, {u"corrected"_s, u"Keanu Reeves"_s}})
                     .corrected,
                 std::optional<QString>(u"Keanu Reeves"_s));
        QVERIFY(!readPeopleSearch({{u"people"_s, people}, {u"corrected"_s, u"Someone"_s}})
                     .corrected.has_value());
    }

    void aPersonPageNeedsSomeone() {
        QVERIFY(!readPerson({}).has_value());
        QVERIFY(!readPerson({{u"person"_s, QJsonObject{{u"name"_s, u"No id"_s}}}}).has_value());
        const auto page = readPerson(
            {{u"person"_s, QJsonObject{{u"tmdbId"_s, 3}, {u"name"_s, u"Ana"_s},
                                       {u"knownFor"_s, u"Directing"_s}, {u"photo"_s, kPhoto}}},
             {u"partial"_s, u"yes"_s}});
        QVERIFY(page.has_value());
        QCOMPARE(page->knownFor, u"Directing"_s);
        QCOMPARE(page->photo, std::optional<QString>(kPhoto));
        // Only a real true says some credits are missing.
        QVERIFY(!page->partial);
    }

    void creditsAreCheckedCappedAndKeptOnce() {
        QJsonArray credits;
        credits.append(creditOf(u"tt1"_s, {}));
        credits.append(creditOf(u"tt2\n"_s));
        credits.append(creditOf(u"nm2"_s));
        QJsonObject foreignPoster = creditOf(u"tt3"_s, {u"director"_s, u"cast"_s, u"cast"_s});
        foreignPoster.insert(u"poster"_s, u"http://image.tmdb.org/t/p/w185/x.jpg"_s);
        credits.append(foreignPoster);
        credits.append(creditOf(u"tt3"_s));
        for (int id = 10; id < 100; ++id) {
            credits.append(creditOf(u"tt%1"_s.arg(id)));
        }
        const auto page = readPerson(
            {{u"person"_s, QJsonObject{{u"tmdbId"_s, 3}, {u"name"_s, u"Ana"_s}}},
             {u"credits"_s, credits}});
        QVERIFY(page.has_value());
        QCOMPARE(page->credits.size(), kMaximumCredits);
        // No role, an id with a line break after it, and a person's id are left out.
        QCOMPARE(page->credits.first().imdbId, u"tt3"_s);
        QCOMPARE(page->credits.first().roles, (QStringList{u"director"_s, u"cast"_s}));
        QVERIFY(!page->credits.first().poster.has_value());
        QCOMPARE(page->credits.at(1).imdbId, u"tt10"_s);
    }

    void aBiographyKeepsItsLinesAndIsCut() {
        const QString text = u"First line\r\nSecond\x01line"_s + QString(3000, u'a');
        const auto page = readPerson(
            {{u"person"_s, QJsonObject{{u"tmdbId"_s, 3}, {u"name"_s, u"Ana"_s},
                                       {u"biography"_s, text}}}});
        QVERIFY(page.has_value() && page->biography.has_value());
        QVERIFY(page->biography->startsWith(u"First line\nSecond line"_s));
        QCOMPARE(page->biography->size(), 2000);
    }
};

QTEST_GUILESS_MAIN(PeopleReadersTest)
#include "tst_people_readers.moc"
