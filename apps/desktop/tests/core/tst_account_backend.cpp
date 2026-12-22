#include "RouteTransport.h"
#include "api/AccountBackend.h"
#include "api/HaloClient.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QTest>

#include <memory>
#include <optional>

using namespace halo::core;
using halo::testing::RouteTransport;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

const QString kServer = u"https://api.test"_s;
const QString kOwn = u"https://own.test/manifest.json"_s;
const QString kCopy = u"https://copy.test/manifest.json"_s;

template <typename T, typename Start>
Result<T> run(Start start) {
    std::optional<Result<T>> result;
    start([&result](Result<T> answer) { result.emplace(std::move(answer)); });
    static_cast<void>(QTest::qWaitFor([&result] { return result.has_value(); }, 5000));
    return std::move(result).value();
}

QJsonObject manifest(const QString& id, const QJsonArray& resources,
                     const QJsonArray& catalogs = {}) {
    return QJsonObject{{u"id"_s, id},
                       {u"version"_s, u"1.0.0"_s},
                       {u"name"_s, id},
                       {u"resources"_s, resources},
                       {u"types"_s, QJsonArray{u"movie"_s, u"series"_s}},
                       {u"catalogs"_s, catalogs},
                       {u"idPrefixes"_s, QJsonArray{u"tt"_s, u"own:"_s}}};
}

QJsonObject streamsOf(const QString& url, const QString& title, const QString& bingeGroup = {}) {
    QJsonObject stream{{u"url"_s, url}, {u"title"_s, title}};
    if (!bingeGroup.isEmpty()) {
        stream.insert(u"behaviorHints"_s, QJsonObject{{u"bingeGroup"_s, bingeGroup}});
    }
    return QJsonObject{{u"streams"_s, QJsonArray{stream}}};
}

/// A server and the account's add-ons, as the routes answer them.
struct Fixture {
    std::shared_ptr<RouteTransport> transport = std::make_shared<RouteTransport>();
    std::unique_ptr<HaloClient> client;
    std::unique_ptr<AccountBackend> backend;

    explicit Fixture(bool serverSplits = true) {
        QJsonObject capabilities{{u"people"_s, false}};
        if (serverSplits) {
            capabilities.insert(u"ownAddonsOnDevice"_s, true);
        }
        transport->json(kServer + u"/capabilities"_s, capabilities);
        const QJsonArray all{u"stream"_s, u"meta"_s, u"subtitles"_s, u"catalog"_s};
        transport->json(
            kServer + u"/addons"_s,
            QJsonObject{
                {u"global"_s,
                 QJsonArray{QJsonObject{{u"id"_s, u"g1"_s},
                                        {u"manifest"_s, manifest(u"global"_s, all)}}}},
                {u"user"_s,
                 QJsonArray{
                     QJsonObject{{u"id"_s, u"own1"_s},
                                 {u"transportUrl"_s, kOwn},
                                 {u"manifest"_s,
                                  manifest(u"own"_s, all,
                                           QJsonArray{QJsonObject{{u"type"_s, u"movie"_s},
                                                                  {u"id"_s, u"top"_s}}})}},
                     // A personal copy of an add-on for everyone: the
                     // server's copy stands in for it.
                     QJsonObject{{u"id"_s, u"copy1"_s},
                                 {u"transportUrl"_s, kCopy},
                                 {u"providedGlobally"_s, true},
                                 {u"manifest"_s, manifest(u"copy"_s, all)}}}}});
        client = std::make_unique<HaloClient>(
            HaloClient::Options{kServer, transport, nullptr, nullptr});
        AccountBackend::Options options;
        options.client = client.get();
        options.transport = transport;
        backend = std::make_unique<AccountBackend>(std::move(options));
    }

    [[nodiscard]] int askedOwn() const { return transport->callsTo(u"https://own.test/"_s); }
    [[nodiscard]] int askedCopy() const { return transport->callsTo(u"https://copy.test/"_s); }
};

}  // namespace

class AccountBackendTest : public QObject {
    Q_OBJECT

private slots:
    void ownStreamsAreAskedHereAndRankedWithTheServers() {
        Fixture fixture;
        fixture.transport->json(
            kServer + u"/streams?type=movie&videoId=tt1&ownAddons=device"_s,
            QJsonObject{{u"results"_s,
                         QJsonArray{QJsonObject{
                             {u"addon"_s, QJsonObject{{u"id"_s, u"g1"_s}, {u"name"_s, u"global"_s}}},
                             {u"streams"_s, streamsOf(u"https://cdn.test/g.mkv"_s,
                                                      u"Film 1080p 2 GB"_s)
                                                .value(u"streams"_s)}}}},
                        {u"errors"_s, QJsonArray()}});
        fixture.transport->json(u"https://own.test/stream/movie/tt1.json"_s,
                                streamsOf(u"https://cdn.test/o.mkv"_s, u"Film 2160p 9 GB"_s));

        const Result<QJsonObject> answer = run<QJsonObject>([&](Reply<QJsonObject> reply) {
            return fixture.backend->getStreams(u"movie"_s, u"tt1"_s, {}, std::move(reply));
        });
        QVERIFY2(answer.has_value(), qPrintable(answer ? QString() : answer.error().message));
        const QJsonArray groups = answer->value(u"results"_s).toArray();
        QCOMPARE(groups.size(), 2);
        // The server's add-ons first, then the own ones, as on the server.
        QCOMPARE(groups.at(0).toObject().value(u"addon"_s).toObject().value(u"id"_s).toString(),
                 u"g1"_s);
        QCOMPARE(groups.at(1).toObject().value(u"addon"_s).toObject().value(u"id"_s).toString(),
                 u"own1"_s);
        // Ranked across both at once: the 2160p source outranks the 1080p one.
        const auto rankOf = [&groups](int group) {
            return groups.at(group).toObject().value(u"streams"_s).toArray().at(0).toObject()
                .value(u"halo"_s).toObject().value(u"rank"_s).toInt(-1);
        };
        QCOMPARE(rankOf(1), 0);
        QCOMPARE(rankOf(0), 1);
        QCOMPARE(fixture.askedOwn(), 1);
        QCOMPARE(fixture.askedCopy(), 0);
    }

    void aServerThatCannotSplitIsAskedForEverything() {
        Fixture fixture(false);
        fixture.transport->json(kServer + u"/streams?type=movie&videoId=tt1"_s,
                                QJsonObject{{u"results"_s, QJsonArray()}, {u"errors"_s, QJsonArray()}});
        const Result<QJsonObject> answer = run<QJsonObject>([&](Reply<QJsonObject> reply) {
            return fixture.backend->getStreams(u"movie"_s, u"tt1"_s, {}, std::move(reply));
        });
        QVERIFY(answer.has_value());
        QCOMPARE(fixture.askedOwn(), 0);
        QCOMPARE(fixture.transport->callsTo(kServer + u"/streams?type=movie&videoId=tt1&ownAddons"_s),
                 0);
    }

    void anUnreachableServerFailsTheStreams() {
        Fixture fixture;
        fixture.transport->json(u"https://own.test/stream/movie/tt1.json"_s,
                                streamsOf(u"https://cdn.test/o.mkv"_s, u"Film"_s));
        fixture.transport->json(kServer + u"/streams?type=movie&videoId=tt1&ownAddons=device"_s,
                                QJsonObject{{u"error"_s, u"down"_s}}, 503);
        const Result<QJsonObject> answer = run<QJsonObject>([&](Reply<QJsonObject> reply) {
            return fixture.backend->getStreams(u"movie"_s, u"tt1"_s, {}, std::move(reply));
        });
        QVERIFY(!answer.has_value());
        QCOMPARE(answer.error().status, 503);
    }

    void subtitlesJoinBothAnswers() {
        Fixture fixture;
        fixture.transport->json(
            kServer + u"/subtitles?type=movie&videoId=tt1&videoHash=0123456789abcdef&ownAddons=device"_s,
            QJsonObject{{u"results"_s,
                         QJsonArray{QJsonObject{
                             {u"addon"_s, QJsonObject{{u"id"_s, u"g1"_s}, {u"name"_s, u"global"_s}}},
                             {u"subtitles"_s, QJsonArray()}}}},
                        {u"errors"_s, QJsonArray()},
                        {u"hashMatched"_s, true}});
        fixture.transport->json(
            u"https://own.test/subtitles/movie/tt1/videoHash=0123456789abcdef.json"_s,
            QJsonObject{{u"subtitles"_s,
                         QJsonArray{QJsonObject{{u"id"_s, u"s1"_s},
                                                {u"url"_s, u"https://cdn.test/s.srt"_s},
                                                {u"lang"_s, u"eng"_s}}}}});
        SubtitleQuery query;
        query.videoHash = u"0123456789abcdef"_s;
        const Result<QJsonObject> answer = run<QJsonObject>([&](Reply<QJsonObject> reply) {
            return fixture.backend->getSubtitles(u"movie"_s, u"tt1"_s, query, std::move(reply));
        });
        QVERIFY2(answer.has_value(), qPrintable(answer ? QString() : answer.error().message));
        const QJsonArray groups = answer->value(u"results"_s).toArray();
        QCOMPARE(groups.size(), 2);
        QCOMPARE(groups.at(1).toObject().value(u"subtitles"_s).toArray().size(), 1);
        QVERIFY(answer->value(u"hashMatched"_s).toBool());
    }

    void theServersTitlePageWinsAndOwnAddonsFillTheGap() {
        Fixture fixture;
        fixture.transport->json(
            kServer + u"/meta?type=movie&id=tt1&ownAddons=device"_s,
            QJsonObject{{u"meta"_s, QJsonObject{{u"id"_s, u"tt1"_s}, {u"name"_s, u"Global"_s}}}});
        fixture.transport->json(
            u"https://own.test/meta/movie/tt1.json"_s,
            QJsonObject{{u"meta"_s, QJsonObject{{u"id"_s, u"tt1"_s}, {u"name"_s, u"Own"_s}}}});
        fixture.transport->json(kServer + u"/meta?type=movie&id=own%3A2&ownAddons=device"_s,
                                QJsonObject{{u"error"_s, u"no metadata found"_s}}, 404);
        fixture.transport->json(
            u"https://own.test/meta/movie/own%3A2.json"_s,
            QJsonObject{{u"meta"_s, QJsonObject{{u"id"_s, u"own:2"_s}, {u"name"_s, u"Own 2"_s}}}});

        const auto nameOf = [&fixture](const QString& id) {
            const Result<QJsonObject> answer = run<QJsonObject>([&](Reply<QJsonObject> reply) {
                return fixture.backend->getMeta(u"movie"_s, id, std::move(reply));
            });
            return answer ? answer->value(u"meta"_s).toObject().value(u"name"_s).toString()
                          : u"error "_s + QString::number(answer.error().status);
        };
        QCOMPARE(nameOf(u"tt1"_s), u"Global"_s);
        QCOMPARE(nameOf(u"own:2"_s), u"Own 2"_s);
        // Both asked the server with the own add-ons left out.
        QCOMPARE(fixture.transport->callsTo(kServer + u"/meta?type=movie&id=tt1&ownAddons=device"_s), 1);
        QCOMPARE(
            fixture.transport->callsTo(kServer + u"/meta?type=movie&id=own%3A2&ownAddons=device"_s), 1);
    }

    void theNextStreamComesFromTheOwnAddonThatServedThisOne() {
        Fixture fixture;
        // Asked without the add-on and its group: the server may not ask it.
        fixture.transport->json(
            kServer + u"/next-episode?type=series&metaId=tt9&videoId=tt9%3A1%3A1&ownAddons=device"_s,
            QJsonObject{{u"video"_s, QJsonObject{{u"id"_s, u"tt9:1:2"_s}}},
                        {u"stream"_s, QJsonValue::Null}});
        fixture.transport->json(
            u"https://own.test/stream/series/tt9%3A1%3A2.json"_s,
            QJsonObject{{u"streams"_s,
                         QJsonArray{QJsonObject{{u"url"_s, u"https://cdn.test/other.mkv"_s},
                                                {u"behaviorHints"_s,
                                                 QJsonObject{{u"bingeGroup"_s, u"other"_s}}}},
                                    QJsonObject{{u"url"_s, u"https://cdn.test/next.mkv"_s},
                                                {u"behaviorHints"_s,
                                                 QJsonObject{{u"bingeGroup"_s, u"same"_s}}}}}}});
        NextEpisodeQuery query;
        query.type = u"series"_s;
        query.metaId = u"tt9"_s;
        query.videoId = u"tt9:1:1"_s;
        query.addonId = u"own1"_s;
        query.bingeGroup = u"same"_s;
        const Result<QJsonObject> answer = run<QJsonObject>([&](Reply<QJsonObject> reply) {
            return fixture.backend->getNextEpisode(query, std::move(reply));
        });
        QVERIFY2(answer.has_value(), qPrintable(answer ? QString() : answer.error().message));
        QCOMPARE(answer->value(u"video"_s).toObject().value(u"id"_s).toString(), u"tt9:1:2"_s);
        QCOMPARE(answer->value(u"stream"_s).toObject().value(u"url"_s).toString(),
                 u"https://cdn.test/next.mkv"_s);
    }

    void anOwnCatalogIsAskedHere() {
        Fixture fixture;
        fixture.transport->json(
            u"https://own.test/catalog/movie/top.json"_s,
            QJsonObject{{u"metas"_s,
                         QJsonArray{QJsonObject{{u"id"_s, u"tt1"_s}, {u"type"_s, u"movie"_s},
                                                {u"name"_s, u"Film"_s}}}}});
        const Result<QJsonObject> answer = run<QJsonObject>([&](Reply<QJsonObject> reply) {
            return fixture.backend->getCatalog(u"own1"_s, u"movie"_s, u"top"_s, {}, std::move(reply));
        });
        QVERIFY2(answer.has_value(), qPrintable(answer ? QString() : answer.error().message));
        QCOMPARE(answer->value(u"metas"_s).toArray().size(), 1);
        QCOMPARE(fixture.transport->callsTo(kServer + u"/catalog"_s), 0);
    }

    void aSavedListIsLearntAgain() {
        Fixture fixture;
        fixture.transport->json(kServer + u"/streams?type=movie&videoId=tt1&ownAddons=device"_s,
                                QJsonObject{{u"results"_s, QJsonArray()}, {u"errors"_s, QJsonArray()}});
        fixture.transport->json(u"https://own.test/stream/movie/tt1.json"_s,
                                streamsOf(u"https://cdn.test/o.mkv"_s, u"Film"_s));
        const auto streams = [&fixture] {
            return run<QJsonObject>([&](Reply<QJsonObject> reply) {
                return fixture.backend->getStreams(u"movie"_s, u"tt1"_s, {}, std::move(reply));
            });
        };
        QVERIFY(streams().has_value());
        QCOMPARE(fixture.transport->callsTo(kServer + u"/addons"_s), 1);
        QVERIFY(streams().has_value());
        QCOMPARE(fixture.transport->callsTo(kServer + u"/addons"_s), 1);

        // The route answers the save and the reads after it alike: the list
        // is empty from now on, and the save's own answer does not matter.
        fixture.transport->json(kServer + u"/addons"_s,
                                QJsonObject{{u"global"_s, QJsonArray()}, {u"user"_s, QJsonArray()}});
        static_cast<void>(run<QList<AddonEntry>>([&](Reply<QList<AddonEntry>> reply) {
            return fixture.backend->putAddons({}, std::move(reply));
        }));
        QCOMPARE(fixture.transport->callsTo(kServer + u"/addons"_s), 2);
        const int ownBefore = fixture.askedOwn();
        QVERIFY(streams().has_value());
        // The list is asked for again, and the add-on that left is not asked.
        QCOMPARE(fixture.transport->callsTo(kServer + u"/addons"_s), 3);
        QCOMPARE(fixture.askedOwn(), ownBefore);
    }

    // A server that holds its own sources back says why; the account's own
    // add-ons still play.
    void aRefusedServerLeavesTheOwnAddonsSources() {
        Fixture fixture;
        const QJsonObject notice{{u"title"_s, u"All used"_s}, {u"label"_s, u"Back at midnight"_s}};
        fixture.transport->json(kServer + u"/streams?type=movie&videoId=tt1&ownAddons=device"_s,
                                {{u"error"_s, u"All used."_s},
                                 {u"code"_s, u"plan_limit_reached"_s},
                                 {u"notice"_s, notice}},
                                403);
        fixture.transport->json(u"https://own.test/stream/movie/tt1.json"_s,
                                streamsOf(u"https://cdn.test/o.mkv"_s, u"Film"_s));
        const auto streams = run<QJsonObject>([&](Reply<QJsonObject> reply) {
            return fixture.backend->getStreams(u"movie"_s, u"tt1"_s, {}, std::move(reply));
        });
        QVERIFY(streams.has_value());
        QCOMPARE(streams->value(u"results"_s).toArray().size(), 1);
        QCOMPARE(streams->value(u"notice"_s).toObject(), notice);
    }

    // Any other refusal is still the request's failure.
    void aRefusalWithoutANoticeIsAFailure() {
        Fixture fixture;
        fixture.transport->json(kServer + u"/streams?type=movie&videoId=tt1&ownAddons=device"_s,
                                {{u"error"_s, u"forbidden"_s}}, 403);
        const auto streams = run<QJsonObject>([&](Reply<QJsonObject> reply) {
            return fixture.backend->getStreams(u"movie"_s, u"tt1"_s, {}, std::move(reply));
        });
        QVERIFY(!streams.has_value());
        QCOMPARE(streams.error().status, 403);
    }
};

QTEST_GUILESS_MAIN(AccountBackendTest)
#include "tst_account_backend.moc"
