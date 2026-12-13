#include "people/PeopleRows.h"
#include "vectors.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QTest>

using namespace halo::core;
using Qt::Literals::StringLiterals::operator""_s;

// Held to `packages/core/test/vectors/people.json`, which the TypeScript and
// Kotlin tests read too.

namespace {

QJsonObject vectors() {
    static const QJsonObject loaded = halo::testing::loadVectors(u"people.json"_s);
    return loaded;
}

QStringList strings(const QJsonValue& value) {
    QStringList list;
    for (const QJsonValue& item : value.toArray()) {
        list.append(item.toString());
    }
    return list;
}

std::optional<QString> text(const QJsonValue& value) {
    return value.isString() ? std::optional(value.toString()) : std::nullopt;
}

PersonSummary personOf(const QJsonObject& row) {
    PersonSummary person;
    person.tmdbId = static_cast<qint64>(row.value(u"tmdbId"_s).toDouble());
    person.name = row.value(u"name"_s).toString();
    person.knownFor = row.value(u"knownFor"_s).toString();
    person.photo = text(row.value(u"photo"_s));
    person.popularity = row.value(u"popularity"_s).toDouble();
    person.knownForTitles = strings(row.value(u"knownForTitles"_s));
    return person;
}

QList<PersonSummary> peopleOf(const QJsonValue& value) {
    QList<PersonSummary> people;
    for (const QJsonValue& row : value.toArray()) {
        people.append(personOf(row.toObject()));
    }
    return people;
}

PersonCredit creditOf(const QJsonObject& row) {
    PersonCredit credit;
    credit.type = row.value(u"type"_s).toString();
    credit.imdbId = row.value(u"imdbId"_s).toString();
    credit.tmdbId = static_cast<qint64>(row.value(u"tmdbId"_s).toDouble());
    credit.name = row.value(u"name"_s).toString();
    credit.year = text(row.value(u"year"_s));
    credit.poster = text(row.value(u"poster"_s));
    credit.roles = strings(row.value(u"roles"_s));
    credit.popularity = row.value(u"popularity"_s).toDouble();
    return credit;
}

QList<PersonCredit> creditsOf(const QJsonValue& value) {
    QList<PersonCredit> credits;
    for (const QJsonValue& row : value.toArray()) {
        credits.append(creditOf(row.toObject()));
    }
    return credits;
}

QString filterName(FilmographyFilter filter) {
    switch (filter) {
    case FilmographyFilter::Acting:
        return u"acting"_s;
    case FilmographyFilter::Directing:
        return u"directing"_s;
    case FilmographyFilter::Writing:
        return u"writing"_s;
    case FilmographyFilter::All:
        break;
    }
    return u"all"_s;
}

FilmographyFilter filterOf(const QString& name) {
    for (const FilmographyFilter filter :
         {FilmographyFilter::Acting, FilmographyFilter::Directing, FilmographyFilter::Writing}) {
        if (filterName(filter) == name) {
            return filter;
        }
    }
    return FilmographyFilter::All;
}

QStringList imdbIds(const QList<PersonCredit>& credits) {
    QStringList ids;
    for (const PersonCredit& credit : credits) {
        ids.append(credit.imdbId);
    }
    return ids;
}

}  // namespace

class PeopleRowsTest : public QObject {
    Q_OBJECT

private slots:
    void whichPeopleSearchShowsBesideTheTitles() {
        for (const QJsonValue& rowValue : vectors().value(u"peopleRow"_s).toArray()) {
            const QJsonObject row = rowValue.toObject();
            const QJsonValue tier = row.value(u"bestTitleTier"_s);
            const QList<PersonSummary> chosen =
                choosePeopleRow(peopleOf(row.value(u"people"_s)), row.value(u"query"_s).toString(),
                                tier.isDouble() ? std::optional(tier.toInt()) : std::nullopt);
            QList<qint64> ids;
            for (const PersonSummary& person : chosen) {
                ids.append(person.tmdbId);
            }
            QList<qint64> want;
            for (const QJsonValue& id : row.value(u"ids"_s).toArray()) {
                want.append(static_cast<qint64>(id.toDouble()));
            }
            QVERIFY2(ids == want, qPrintable(row.value(u"query"_s).toString()));
        }
    }

    void theBestTitleTier() {
        for (const QJsonValue& rowValue : vectors().value(u"bestTitleTier"_s).toArray()) {
            const QJsonObject row = rowValue.toObject();
            const QJsonValue tier = row.value(u"tier"_s);
            QCOMPARE(bestTitleTier(strings(row.value(u"names"_s)), row.value(u"query"_s).toString(),
                                   2026),
                     tier.isDouble() ? std::optional(tier.toInt()) : std::nullopt);
        }
    }

    void theExactNamePerson() {
        for (const QJsonValue& rowValue : vectors().value(u"exactNamePerson"_s).toArray()) {
            const QJsonObject row = rowValue.toObject();
            const auto person =
                exactNamePerson(peopleOf(row.value(u"people"_s)), row.value(u"name"_s).toString());
            const QJsonValue id = row.value(u"id"_s);
            QVERIFY2(person.has_value() == id.isDouble(),
                     qPrintable(row.value(u"name"_s).toString()));
            if (person.has_value()) {
                QCOMPARE(person->tmdbId, static_cast<qint64>(id.toDouble()));
            }
        }
    }

    void creditsAsSearchTitles() {
        const QJsonObject row = vectors().value(u"creditTitles"_s).toObject();
        const QList<SearchTitle> titles = creditTitles(creditsOf(row.value(u"credits"_s)));
        const QJsonArray want = row.value(u"titles"_s).toArray();
        QCOMPARE(titles.size(), want.size());
        for (int index = 0; index < titles.size(); ++index) {
            QCOMPARE(QJsonValue(titles.at(index)), want.at(index));
        }
    }

    void theLineUnderAPersonsName() {
        for (const QJsonValue& rowValue : vectors().value(u"personRowLine"_s).toArray()) {
            const QJsonObject row = rowValue.toObject();
            PersonSummary person;
            person.knownFor = row.value(u"knownFor"_s).toString();
            person.knownForTitles = strings(row.value(u"knownForTitles"_s));
            QCOMPARE(personRowLine(person), row.value(u"line"_s).toString());
        }
    }

    void theFilmography() {
        const QJsonObject all = vectors().value(u"filmography"_s).toObject();
        const QList<PersonCredit> credits = creditsOf(all.value(u"credits"_s));
        const QJsonObject byFilter = all.value(u"byFilter"_s).toObject();
        for (auto it = byFilter.begin(); it != byFilter.end(); ++it) {
            QVERIFY2(imdbIds(filmography(credits, filterOf(it.key()))) == strings(it.value()),
                     qPrintable(it.key()));
        }
        const auto names = [](const QList<FilmographyFilter>& filters) {
            QStringList list;
            for (const FilmographyFilter filter : filters) {
                list.append(filterName(filter));
            }
            return list;
        };
        QCOMPARE(names(filmographyFilters(credits)), strings(all.value(u"filters"_s)));
        QCOMPARE(names(filmographyFilters({credits.first()})),
                 strings(all.value(u"directorOnlyFilters"_s)));
        QCOMPARE(names(filmographyFilters({})), (QStringList{u"all"_s}));
        for (const QJsonValue& rowValue : all.value(u"creditLines"_s).toArray()) {
            const QJsonObject row = rowValue.toObject();
            QCOMPARE(creditLine(credits.at(row.value(u"index"_s).toInt())),
                     row.value(u"line"_s).toString());
        }
        for (const QJsonValue& rowValue : all.value(u"roleLabels"_s).toArray()) {
            const QJsonObject row = rowValue.toObject();
            QCOMPARE(creditRoleLabel(strings(row.value(u"roles"_s))),
                     row.value(u"label"_s).toString());
        }
    }

    void misspelledNames() {
        for (const QJsonValue& rowValue : vectors().value(u"closestWords"_s).toArray()) {
            const QJsonObject row = rowValue.toObject();
            QCOMPARE(closestPeopleWords(row.value(u"query"_s).toString()),
                     strings(row.value(u"words"_s)));
        }
        for (const QJsonValue& rowValue : vectors().value(u"editDistance"_s).toArray()) {
            const QJsonObject row = rowValue.toObject();
            QCOMPARE(editDistance(row.value(u"a"_s).toString(), row.value(u"b"_s).toString(),
                                  row.value(u"limit"_s).toInt()),
                     row.value(u"distance"_s).toInt());
        }
        for (const QJsonValue& rowValue : vectors().value(u"allowedDistance"_s).toArray()) {
            const QJsonObject row = rowValue.toObject();
            QCOMPARE(allowedDistance(row.value(u"length"_s).toInt()),
                     row.value(u"allowed"_s).toInt());
        }
    }
};

QTEST_MAIN(PeopleRowsTest)
#include "tst_people_rows.moc"
