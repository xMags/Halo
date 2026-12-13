#include "RouteTransport.h"
#include "device/DeviceBackend.h"
#include "device/DeviceStore.h"
#include "people/ClosestPeople.h"
#include "people/PeopleAnswers.h"
#include "people/PeopleReaders.h"
#include "people/TmdbClient.h"
#include "vectors.h"

#include <QElapsedTimer>
#include <QJsonArray>
#include <QTemporaryDir>
#include <QTest>

using namespace halo::core;
using namespace halo::core::people;
using halo::testing::RouteTransport;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

template <typename T, typename Start>
Result<T> run(Start start) {
    std::optional<Result<T>> result;
    start([&result](Result<T> answer) { result.emplace(std::move(answer)); });
    static_cast<void>(QTest::qWaitFor([&result] { return result.has_value(); }, 5000));
    return std::move(result).value();
}

RouteAnswer answerOf(const std::function<void(AnswerReply)>& start) {
    std::optional<RouteAnswer> answer;
    start([&answer](RouteAnswer a) { answer = std::move(a); });
    static_cast<void>(QTest::qWaitFor([&answer] { return answer.has_value(); }, 5000));
    return answer.value_or(RouteAnswer{0, {}});
}

const QString kApi = u"https://api.themoviedb.org"_s;
const QString kKey = u"0123456789abcdef0123456789abcdef"_s;

TmdbPersonSummary personFrom(const QJsonObject& object) {
    return TmdbPersonSummary{static_cast<qint64>(object.value(u"tmdbId"_s).toDouble()),
                             object.value(u"name"_s).toString(),
                             object.value(u"knownFor"_s).toString(),
                             std::nullopt,
                             object.value(u"popularity"_s).toDouble(),
                             {}};
}

QJsonObject nolanSearch() {
    QJsonArray results{
        QJsonObject{{u"id"_s, 525},
                    {u"name"_s, u" Christopher Nolan "_s},
                    {u"known_for_department"_s, u"Directing"_s},
                    {u"profile_path"_s, u"/xuAIuYSmsUzKlUMBFGVZaWsY3DZ.jpg"_s},
                    {u"popularity"_s, 12},
                    {u"known_for"_s, QJsonArray{QJsonObject{{u"title"_s, u"Inception"_s}},
                                                QJsonObject{{u"name"_s, u"Westworld"_s}},
                                                QJsonObject{{u"title"_s, u"Interstellar"_s}},
                                                QJsonObject{{u"title"_s, u"Tenet"_s}}}}},
        QJsonObject{{u"id"_s, 8},
                    {u"name"_s, u"Someone"_s},
                    {u"known_for_department"_s, u"Lighting"_s},
                    {u"profile_path"_s, u"../evil.jpg"_s}},
    };
    for (int i = 0; i < 10; ++i) {
        results.append(QJsonObject{{u"id"_s, 100 + i}, {u"name"_s, u"Person %1"_s.arg(i)}});
    }
    return QJsonObject{{u"results"_s, results}};
}

class MarkerProtector final : public downloads::DataProtector {
public:
    std::optional<QByteArray> protect(QByteArrayView plain) const override {
        return QByteArray("SEALED:") + plain.toByteArray();
    }
    std::optional<QByteArray> unprotect(QByteArrayView sealed) const override {
        return sealed.startsWith("SEALED:") ? std::optional<QByteArray>(sealed.sliced(7).toByteArray())
                                            : std::nullopt;
    }
};

}  // namespace

class TmdbTest : public QObject {
    Q_OBJECT

private slots:
    void vectorsCredentialsByShape() {
        const QJsonObject vectors = halo::testing::loadVectors(u"people.json"_s);
        const QJsonArray rows = vectors.value(u"credentials"_s).toArray();
        QVERIFY(!rows.isEmpty());
        for (const QJsonValue& value : rows) {
            const QJsonObject row = value.toObject();
            const auto parsed = parseTmdbCredential(row.value(u"pasted"_s).toString());
            const QJsonValue kind = row.value(u"kind"_s);
            if (kind.isNull()) {
                QVERIFY2(!parsed.has_value(), qPrintable(row.value(u"pasted"_s).toString().left(40)));
                continue;
            }
            QVERIFY(parsed.has_value());
            QCOMPARE(parsed->kind == TmdbCredential::Kind::ApiKey ? u"apiKey"_s : u"readToken"_s,
                     kind.toString());
            if (row.contains(u"value"_s)) {
                QCOMPARE(parsed->value, row.value(u"value"_s).toString());
            }
        }
    }

    void vectorsMisspelledNames() {
        const QJsonObject vectors = halo::testing::loadVectors(u"people.json"_s);
        for (const QJsonValue& value : vectors.value(u"closestWords"_s).toArray()) {
            const QJsonObject row = value.toObject();
            QStringList expected;
            for (const QJsonValue& word : row.value(u"words"_s).toArray()) {
                expected.append(word.toString());
            }
            QCOMPARE(closestPeopleWords(row.value(u"query"_s).toString()), expected);
        }
        for (const QJsonValue& value : vectors.value(u"editDistance"_s).toArray()) {
            const QJsonObject row = value.toObject();
            QCOMPARE(editDistance(row.value(u"a"_s).toString(), row.value(u"b"_s).toString(),
                                  row.value(u"limit"_s).toInt()),
                     row.value(u"distance"_s).toInt());
        }
        for (const QJsonValue& value : vectors.value(u"allowedDistance"_s).toArray()) {
            const QJsonObject row = value.toObject();
            QCOMPARE(allowedDistance(row.value(u"length"_s).toInt()), row.value(u"allowed"_s).toInt());
        }
        for (const QJsonValue& value : vectors.value(u"closestPeople"_s).toArray()) {
            const QJsonObject row = value.toObject();
            const QJsonObject answers = row.value(u"answers"_s).toObject();
            const auto closest = run<std::optional<ClosestPeople>>([&](auto reply) {
                closestPeople(
                    [answers](const QString& word, Reply<QList<TmdbPersonSummary>> answer) {
                        QList<TmdbPersonSummary> people;
                        for (const QJsonValue& person : answers.value(word).toArray()) {
                            people.append(personFrom(person.toObject()));
                        }
                        QTimer::singleShot(0, [answer, people] { answer(people); });
                    },
                    row.value(u"query"_s).toString(), reply);
            });
            QVERIFY(closest.has_value());
            const QString query = row.value(u"query"_s).toString();
            if (row.value(u"corrected"_s).isNull()) {
                QVERIFY2(!closest->has_value(), qPrintable(query));
            } else {
                QVERIFY2(closest->has_value(), qPrintable(query));
                QCOMPARE((*closest)->corrected, row.value(u"corrected"_s).toString());
            }
            QList<qint64> ids;
            if (closest->has_value()) {
                for (const TmdbPersonSummary& person : (*closest)->people) {
                    ids.append(person.tmdbId);
                }
            }
            QList<qint64> expected;
            for (const QJsonValue& id : row.value(u"ids"_s).toArray()) {
                expected.append(static_cast<qint64>(id.toDouble()));
            }
            QCOMPARE(ids, expected);
        }
        for (const QJsonValue& value : vectors.value(u"endAtSentence"_s).toArray()) {
            const QJsonObject row = value.toObject();
            QCOMPARE(endAtSentence(row.value(u"text"_s).toString(), row.value(u"max"_s).toInt()),
                     row.value(u"cut"_s).toString());
        }
    }

    void creditsKeepFilmsAndSeriesMergeRolesMostPopularFirst() {
        const QJsonObject combined{
            {u"cast"_s,
             QJsonArray{
                 QJsonObject{{u"media_type"_s, u"movie"_s}, {u"id"_s, 1}, {u"title"_s, u"Tenet"_s},
                             {u"release_date"_s, u"2020-08-22"_s}, {u"popularity"_s, 40},
                             {u"character"_s, u"Cameo"_s}, {u"poster_path"_s, u"/tenet.jpg"_s}},
                 QJsonObject{{u"media_type"_s, u"tv"_s}, {u"id"_s, 2}, {u"name"_s, u"The Talk Show"_s},
                             {u"popularity"_s, 90}, {u"genre_ids"_s, QJsonArray{10767}}},
                 QJsonObject{{u"media_type"_s, u"movie"_s}, {u"id"_s, 3}, {u"title"_s, u"A Documentary"_s},
                             {u"popularity"_s, 80}, {u"character"_s, u"Himself - Interviewee"_s}},
                 QJsonObject{{u"media_type"_s, u"person"_s}, {u"id"_s, 4}, {u"name"_s, u"Not a title"_s}},
             }},
            {u"crew"_s,
             QJsonArray{
                 QJsonObject{{u"media_type"_s, u"movie"_s}, {u"id"_s, 1}, {u"title"_s, u"Tenet"_s},
                             {u"job"_s, u"Director"_s}, {u"department"_s, u"Directing"_s}, {u"popularity"_s, 40}},
                 QJsonObject{{u"media_type"_s, u"movie"_s}, {u"id"_s, 1}, {u"title"_s, u"Tenet"_s},
                             {u"job"_s, u"Screenplay"_s}, {u"department"_s, u"Writing"_s}, {u"popularity"_s, 40}},
                 QJsonObject{{u"media_type"_s, u"movie"_s}, {u"id"_s, 5}, {u"title"_s, u"Interstellar"_s},
                             {u"job"_s, u"Director"_s}, {u"department"_s, u"Directing"_s}, {u"popularity"_s, 60},
                             {u"release_date"_s, u"2014"_s}},
                 QJsonObject{{u"media_type"_s, u"tv"_s}, {u"id"_s, 6}, {u"name"_s, u"Westworld"_s},
                             {u"job"_s, u"Writer"_s}, {u"department"_s, u"Writing"_s}, {u"popularity"_s, 50},
                             {u"genre_ids"_s, QJsonArray{18}}},
             }},
        };
        const QList<CreditCandidate> credits = selectCredits(combined);
        QStringList names;
        for (const CreditCandidate& credit : credits) {
            names.append(credit.name);
        }
        QCOMPARE(names, (QStringList{u"Interstellar"_s, u"Westworld"_s, u"Tenet"_s}));
        QCOMPARE(credits.at(2).roles, (QStringList{u"cast"_s, u"director"_s, u"writer"_s}));
        QCOMPARE(credits.at(2).character.value_or(QString()), u"Cameo"_s);
        QCOMPARE(credits.at(2).year.value_or(QString()), u"2020"_s);
        QVERIFY(!credits.at(0).year.has_value());
        QCOMPARE(credits.at(1).type, u"series"_s);
        QCOMPARE(credits.at(2).poster.value_or(QString()), u"https://image.tmdb.org/t/p/w342/tenet.jpg"_s);
    }

    void aReadTokenIsABearerAndAnApiKeyAParameter() {
        auto token = std::make_shared<RouteTransport>();
        token->json(kApi + u"/3/search/person?query=nolan&include_adult=false"_s, nolanSearch());
        const TmdbClient client({{TmdbCredential::Kind::ReadToken, u"tok.en.value"_s}, token, {}, {}});
        const auto people = run<QList<TmdbPersonSummary>>(
            [&](auto reply) { client.searchPeople(u"nolan"_s, reply); });
        QVERIFY(people.has_value());
        QCOMPARE(people->size(), 8);
        QCOMPARE(people->at(0).name, u"Christopher Nolan"_s);
        QCOMPARE(people->at(0).photo.value_or(QString()),
                 u"https://image.tmdb.org/t/p/w185/xuAIuYSmsUzKlUMBFGVZaWsY3DZ.jpg"_s);
        QCOMPARE(people->at(0).knownForTitles,
                 (QStringList{u"Inception"_s, u"Westworld"_s, u"Interstellar"_s}));
        QVERIFY(!people->at(1).photo.has_value());
        QVERIFY(people->at(1).knownFor.isEmpty());
        bool bearer = false;
        for (const auto& [name, value] : token->requests.at(0).headers) {
            bearer = bearer || (name == "Authorization" && value == "Bearer tok.en.value");
        }
        QVERIFY(bearer);
        // Cached: the same query again asks nothing.
        QVERIFY(run<QList<TmdbPersonSummary>>([&](auto reply) {
                    client.searchPeople(u" Nolan "_s, reply);
                }).has_value());
        QCOMPARE(token->calls.size(), 1);

        auto key = std::make_shared<RouteTransport>();
        key->json(kApi + u"/3/search/person?query=nolan&include_adult=false&api_key="_s + kKey,
                  nolanSearch());
        const TmdbClient keyed({{TmdbCredential::Kind::ApiKey, kKey}, key, {}, {}});
        QCOMPARE(run<QList<TmdbPersonSummary>>([&](auto reply) {
                     keyed.searchPeople(u"nolan"_s, reply);
                 })->size(),
                 8);
        for (const auto& [name, value] : key->requests.at(0).headers) {
            QVERIFY(name != "Authorization");
        }
    }

    void aRefusedCredentialIsReportedAndNeverLogged() {
        auto transport = std::make_shared<RouteTransport>();
        transport->text(kApi + u"/3/search/person?query=nolan&include_adult=false&api_key="_s + kKey,
                        "{}", 401);
        int refused = 0;
        const TmdbClient client({{TmdbCredential::Kind::ApiKey, kKey}, transport, {}, [&refused] {
                                     ++refused;
                                 }});
        const auto answer =
            run<QList<TmdbPersonSummary>>([&](auto reply) { client.searchPeople(u"nolan"_s, reply); });
        QVERIFY(!answer.has_value());
        QVERIFY(!answer.error().message.contains(u"0123456789abcdef"_s));
        QCOMPARE(refused, 1);
    }

    void answersHaveTheServerContract() {
        auto t = std::make_shared<RouteTransport>();
        t->json(kApi + u"/3/search/person?query=nobody%20here&include_adult=false"_s,
                {{u"results"_s, QJsonArray()}});
        t->json(kApi + u"/3/search/person?query=nobody&include_adult=false"_s, {{u"results"_s, QJsonArray()}});
        t->json(kApi + u"/3/search/person?query=here&include_adult=false"_s, {{u"results"_s, QJsonArray()}});
        t->json(kApi + u"/3/person/525?append_to_response=combined_credits,external_ids"_s,
                {{u"id"_s, 525},
                 {u"name"_s, u"Christopher Nolan"_s},
                 {u"biography"_s, u"  First one. Second one. "_s},
                 {u"known_for_department"_s, u"Directing"_s},
                 {u"combined_credits"_s,
                  QJsonObject{{u"cast"_s, QJsonArray()},
                              {u"crew"_s, QJsonArray{QJsonObject{{u"media_type"_s, u"movie"_s},
                                                                 {u"id"_s, 157336},
                                                                 {u"title"_s, u"Interstellar"_s},
                                                                 {u"job"_s, u"Director"_s},
                                                                 {u"release_date"_s, u"2014-11-05"_s},
                                                                 {u"popularity"_s, 60}}}}}}});
        t->json(kApi + u"/3/movie/157336/external_ids"_s, {{u"imdb_id"_s, u"tt0816692"_s}});
        t->json(kApi + u"/3/find/tt0816692?external_source=imdb_id"_s,
                {{u"movie_results"_s, QJsonArray{QJsonObject{{u"id"_s, 157336},
                                                             {u"title"_s, u"Interstellar"_s},
                                                             {u"release_date"_s, u"2014-11-05"_s}}}},
                 {u"tv_results"_s, QJsonArray()},
                 {u"person_results"_s, QJsonArray()}});
        t->json(kApi + u"/3/find/nm0634240?external_source=imdb_id"_s,
                {{u"movie_results"_s, QJsonArray()},
                 {u"tv_results"_s, QJsonArray()},
                 {u"person_results"_s,
                  QJsonArray{QJsonObject{{u"id"_s, 525}, {u"name"_s, u"Christopher Nolan"_s}}}}});
        t->json(kApi + u"/3/find/121361?external_source=tvdb_id"_s,
                {{u"movie_results"_s, QJsonArray()},
                 {u"tv_results"_s, QJsonArray{QJsonObject{{u"id"_s, 1399},
                                                          {u"name"_s, u"Game of Thrones"_s},
                                                          {u"first_air_date"_s, u"2011-04-17"_s}}}},
                 {u"person_results"_s, QJsonArray()}});
        t->json(kApi + u"/3/tv/1399/external_ids"_s, {{u"imdb_id"_s, u"tt0944947"_s}});
        const TmdbClient client({{TmdbCredential::Kind::ReadToken, u"t"_s}, t, {}, {}});

        RouteAnswer a = answerOf([&](AnswerReply r) { peopleSearchAnswer(client, u"x"_s, r); });
        QCOMPARE(a.status, 400);
        QCOMPARE(a.body.value(u"error"_s).toString(), u"q must be 2 to 120 characters"_s);
        a = answerOf([&](AnswerReply r) { peopleSearchAnswer(client, u"nobody here"_s, r); });
        QCOMPARE(a.status, 200);
        QCOMPARE(a.body, (QJsonObject{{u"people"_s, QJsonArray()}}));

        a = answerOf([&](AnswerReply r) { personAnswer(client, u"525"_s, r); });
        QCOMPARE(a.status, 200);
        const std::optional<PersonDetail> person = readPerson(a.body);
        QVERIFY(person.has_value());
        QCOMPARE(person->biography.value_or(QString()), u"First one. Second one."_s);
        QCOMPARE(person->credits.size(), 1);
        QCOMPARE(person->credits.at(0).imdbId, u"tt0816692"_s);
        QVERIFY(!person->partial);
        QCOMPARE(answerOf([&](AnswerReply r) { personAnswer(client, u"0"_s, r); }).status, 400);
        QCOMPARE(answerOf([&](AnswerReply r) { personAnswer(client, u"12abc"_s, r); }).status, 400);
        a = answerOf([&](AnswerReply r) { personAnswer(client, u"999"_s, r); });
        QCOMPARE(a.status, 404);
        QCOMPARE(a.body.value(u"error"_s).toString(), u"person not found"_s);

        a = answerOf([&](AnswerReply r) { lookupAnswer(client, u"imdb"_s, u"tt0816692"_s, r); });
        QCOMPARE(a.body, (QJsonObject{{u"kind"_s, u"title"_s},
                                      {u"type"_s, u"movie"_s},
                                      {u"id"_s, u"tt0816692"_s},
                                      {u"name"_s, u"Interstellar"_s},
                                      {u"year"_s, u"2014"_s},
                                      {u"poster"_s, QJsonValue::Null}}));
        a = answerOf([&](AnswerReply r) { lookupAnswer(client, u"imdb"_s, u"nm0634240"_s, r); });
        QCOMPARE(a.body, (QJsonObject{{u"kind"_s, u"person"_s},
                                      {u"tmdbId"_s, 525},
                                      {u"name"_s, u"Christopher Nolan"_s},
                                      {u"photo"_s, QJsonValue::Null}}));
        a = answerOf([&](AnswerReply r) { lookupAnswer(client, u"tvdb"_s, u"121361"_s, r); });
        QCOMPARE(a.body.value(u"id"_s).toString(), u"tt0944947"_s);
        QCOMPARE(answerOf([&](AnswerReply r) { lookupAnswer(client, u"tvdb"_s, u"abc"_s, r); }).status, 400);
        QCOMPARE(answerOf([&](AnswerReply r) { lookupAnswer(client, u"imdb"_s, u"xx1"_s, r); }).status, 400);
        QCOMPARE(answerOf([&](AnswerReply r) { lookupAnswer(client, u"other"_s, u"1"_s, r); }).status, 400);
        a = answerOf([&](AnswerReply r) { lookupAnswer(client, u"imdb"_s, u"tt0000001"_s, r); });
        QCOMPARE(a.status, 404);
        QCOMPARE(a.body.value(u"error"_s).toString(), u"not found"_s);
    }

    void anUpstreamFailureIsA502() {
        auto t = std::make_shared<RouteTransport>();
        t->text(kApi + u"/3/search/person?query=nolan&include_adult=false"_s, "{}", 500);
        const TmdbClient client({{TmdbCredential::Kind::ReadToken, u"t"_s}, t, {}, {}});
        const RouteAnswer a = answerOf([&](AnswerReply r) { peopleSearchAnswer(client, u"nolan"_s, r); });
        QCOMPARE(a.status, 502);
        QCOMPARE(a.body.value(u"error"_s).toString(), u"lookup failed"_s);
    }

    void creditMappingStopsAtItsBudget() {
        QList<CreditCandidate> candidates;
        for (int i = 0; i < 4; ++i) {
            candidates.append(CreditCandidate{u"movie"_s, i + 1, u"Film %1"_s.arg(i), {}, {},
                                              {u"cast"_s}, {}, 0});
        }
        std::optional<CreditMapping> mapping;
        QElapsedTimer timer;
        timer.start();
        mapCreditsToImdb(
            [](const QString&, qint64 tmdbId, Reply<std::optional<QString>> reply) {
                if (tmdbId == 1) {
                    QTimer::singleShot(0, [reply] { reply(std::optional<QString>(u"tt1"_s)); });
                } else if (tmdbId == 2) {
                    QTimer::singleShot(0, [reply] { reply(std::optional<QString>()); });
                }
                // Anything else never answers.
            },
            candidates, [&mapping](CreditMapping m) { mapping = std::move(m); }, 30, 2);
        QVERIFY(QTest::qWaitFor([&mapping] { return mapping.has_value(); }, 2000));
        QCOMPARE(mapping->credits.size(), 1);
        QCOMPARE(mapping->credits.at(0).imdbId, u"tt1"_s);
        QVERIFY(mapping->partial);
        QVERIFY(timer.elapsed() < 1000);
    }

    void deviceFeaturesFollowTheSavedKey() {
        QTemporaryDir dir;
        MarkerProtector protector;
        device::DeviceStore store(dir.path(), &protector);
        QVERIFY(run<std::monostate>([&](auto reply) { store.open(reply); }).has_value());
        auto transport = std::make_shared<RouteTransport>();
        transport->json(kApi + u"/3/search/person?query=nolan&include_adult=false&api_key="_s + kKey,
                        {{u"results"_s, QJsonArray{QJsonObject{{u"id"_s, 525},
                                                               {u"name"_s, u"Christopher Nolan"_s},
                                                               {u"popularity"_s, 10}}}}});
        std::optional<TmdbCredential> key;
        device::DeviceBackend backend({&store, transport, 2000, {}, {}, [&key] { return key; }, {}});
        auto capabilities =
            run<QJsonObject>([&](auto reply) { static_cast<void>(backend.getCapabilities(reply)); });
        QCOMPARE(*capabilities, (QJsonObject{{u"people"_s, false},
                                             {u"lookup"_s, false},
                                             {u"magnets"_s, false},
                                             {u"magnetsCachedOnly"_s, true}}));
        auto found = run<QJsonObject>(
            [&](auto reply) { static_cast<void>(backend.searchPeople(u"nolan"_s, reply)); });
        QCOMPARE(found.error().status, 404);

        key = TmdbCredential{TmdbCredential::Kind::ApiKey, kKey};
        capabilities =
            run<QJsonObject>([&](auto reply) { static_cast<void>(backend.getCapabilities(reply)); });
        QVERIFY(capabilities->value(u"people"_s).toBool());
        QVERIFY(capabilities->value(u"lookup"_s).toBool());
        found = run<QJsonObject>(
            [&](auto reply) { static_cast<void>(backend.searchPeople(u"nolan"_s, reply)); });
        QCOMPARE(readPeopleSearch(*found).people.at(0).name, u"Christopher Nolan"_s);
        const auto tooShort = run<QJsonObject>(
            [&](auto reply) { static_cast<void>(backend.searchPeople(u"x"_s, reply)); });
        QCOMPARE(tooShort.error().status, 400);
    }

    void aRefusedKeyTurnsTheFeaturesOffUntilReplaced() {
        QTemporaryDir dir;
        MarkerProtector protector;
        device::DeviceStore store(dir.path(), &protector);
        QVERIFY(run<std::monostate>([&](auto reply) { store.open(reply); }).has_value());
        auto transport = std::make_shared<RouteTransport>();
        transport->text(kApi + u"/3/search/person?query=nolan&include_adult=false&api_key="_s + kKey,
                        "{}", 401);
        std::optional<TmdbCredential> key = TmdbCredential{TmdbCredential::Kind::ApiKey, kKey};
        QStringList refused;
        device::DeviceBackend backend({&store, transport, 2000, {}, {}, [&key] { return key; },
                                       [&refused](const TmdbCredential& c) { refused.append(c.value); }});
        const auto failed = run<QJsonObject>(
            [&](auto reply) { static_cast<void>(backend.searchPeople(u"nolan"_s, reply)); });
        QCOMPARE(failed.error().status, 502);
        QCOMPARE(refused, QStringList{kKey});
        auto capabilities =
            run<QJsonObject>([&](auto reply) { static_cast<void>(backend.getCapabilities(reply)); });
        QVERIFY(!capabilities->value(u"people"_s).toBool());
        key = TmdbCredential{TmdbCredential::Kind::ApiKey, u"fedcba9876543210fedcba9876543210"_s};
        capabilities =
            run<QJsonObject>([&](auto reply) { static_cast<void>(backend.getCapabilities(reply)); });
        QVERIFY(capabilities->value(u"people"_s).toBool());
    }
};

QTEST_GUILESS_MAIN(TmdbTest)
#include "tst_tmdb.moc"
