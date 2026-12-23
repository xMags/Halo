#include "FakeTransport.h"
#include "api/HaloClient.h"

#include <QJsonArray>
#include <QSignalSpy>
#include <QTest>

using halo::core::Error;
using halo::core::ErrorKind;
using halo::core::HaloClient;
using halo::core::Result;
using halo::testing::FakeTokens;
using halo::testing::FakeTransport;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

QJsonObject meBody(const QString& name = u"admin"_s) {
    return {{u"id"_s, u"u1"_s}, {u"username"_s, name}, {u"isAdmin"_s, true}, {u"createdAt"_s, 5}};
}

QByteArray authorization(const halo::core::HttpRequest& request) {
    for (const auto& [key, value] : request.headers) {
        if (key == "Authorization") {
            return value;
        }
    }
    return {};
}

}  // namespace

class HaloClientTest : public QObject {
    Q_OBJECT

private:
    struct Rig {
        std::shared_ptr<FakeTransport> transport = std::make_shared<FakeTransport>();
        std::shared_ptr<FakeTokens> tokens = std::make_shared<FakeTokens>();
        int signedOut = 0;
        std::unique_ptr<HaloClient> client;

        explicit Rig(bool withTokens = true) {
            client = std::make_unique<HaloClient>(HaloClient::Options{
                u"https://halo.test/"_s, transport,
                withTokens ? std::shared_ptr<halo::core::TokenProvider>(tokens) : nullptr,
                [this] { ++signedOut; }});
        }
    };

    /// Runs `start` with a reply that stores its result, and waits for it.
    template <typename T, typename Start>
    static Result<T> run(Start start) {
        std::optional<Result<T>> result;
        start([&result](Result<T> answer) { result.emplace(std::move(answer)); });
        if (!QTest::qWaitFor([&result] { return result.has_value(); }, 3000)) {
            return std::unexpected(Error{ErrorKind::Network, u"no answer within 3 s"_s});
        }
        return std::move(*result);
    }

private slots:
    void aSuccessSendsTheTokenAndReadsTheAnswer() {
        Rig rig;
        rig.transport->queue.push_back(FakeTransport::json(200, meBody()));
        const auto me = run<halo::core::Me>([&](auto reply) { rig.client->getMe(reply); });
        QVERIFY(me.has_value());
        QCOMPARE(me->username, u"admin"_s);
        QVERIFY(me->isAdmin);
        QCOMPARE(rig.transport->requests.size(), size_t{1});
        QCOMPARE(rig.transport->requests[0].url.toString(), u"https://halo.test/auth/me"_s);
        QCOMPARE(authorization(rig.transport->requests[0]), QByteArray("Bearer token-1"));
    }

    void aRefusedTokenIsRefreshedOnceAndTheRequestRetried() {
        Rig rig;
        rig.transport->queue.push_back(FakeTransport::text(401, "no"));
        rig.transport->queue.push_back(FakeTransport::json(200, meBody()));
        const auto me = run<halo::core::Me>([&](auto reply) { rig.client->getMe(reply); });
        QVERIFY(me.has_value());
        QCOMPARE(rig.tokens->refreshCount, 1);
        QCOMPARE(rig.transport->requests.size(), size_t{2});
        QCOMPARE(authorization(rig.transport->requests[1]), QByteArray("Bearer token-2"));
        QCOMPARE(rig.signedOut, 0);
    }

    void aRefreshTheServerRejectsSignsOut() {
        Rig rig;
        rig.tokens->refreshAnswer = std::optional<QString>();
        rig.transport->queue.push_back(FakeTransport::text(401, "no"));
        const auto me = run<halo::core::Me>([&](auto reply) { rig.client->getMe(reply); });
        QVERIFY(!me.has_value());
        QCOMPARE(me.error().kind, ErrorKind::Unauthorized);
        QCOMPARE(rig.signedOut, 1);
        QCOMPARE(rig.transport->requests.size(), size_t{1});
    }

    void aRefreshThatCouldNotBeTriedNeverSignsOut() {
        Rig rig;
        rig.tokens->refreshAnswer = std::unexpected(Error{ErrorKind::Network, u"offline"_s});
        rig.transport->queue.push_back(FakeTransport::text(401, "no"));
        const auto me = run<halo::core::Me>([&](auto reply) { rig.client->getMe(reply); });
        QVERIFY(!me.has_value());
        QCOMPARE(me.error().kind, ErrorKind::Network);
        QCOMPARE(rig.signedOut, 0);
    }

    void aSecondRefusalAfterARefreshKeepsTheSession() {
        Rig rig;
        rig.transport->queue.push_back(FakeTransport::text(401, "no"));
        rig.transport->queue.push_back(FakeTransport::text(401, "still no"));
        const auto me = run<halo::core::Me>([&](auto reply) { rig.client->getMe(reply); });
        QVERIFY(!me.has_value());
        QCOMPARE(me.error().kind, ErrorKind::Unauthorized);
        QCOMPARE(me.error().status, 401);
        QCOMPARE(rig.tokens->refreshCount, 1);
        QCOMPARE(rig.transport->requests.size(), size_t{2});
        QCOMPARE(rig.signedOut, 0);
    }

    void aNetworkFailureNeverSignsOut() {
        Rig rig;
        rig.transport->queue.push_back(FakeTransport::networkFailure());
        const auto me = run<halo::core::Me>([&](auto reply) { rig.client->getMe(reply); });
        QVERIFY(!me.has_value());
        QCOMPARE(me.error().kind, ErrorKind::Network);
        QCOMPARE(rig.signedOut, 0);
        QCOMPARE(rig.tokens->refreshCount, 0);
    }

    void withoutAProviderARefusalIsFinal() {
        Rig rig(false);
        rig.transport->queue.push_back(FakeTransport::text(401, "no"));
        const auto me = run<halo::core::Me>([&](auto reply) { rig.client->getMe(reply); });
        QVERIFY(!me.has_value());
        QCOMPARE(rig.signedOut, 1);
        QVERIFY(authorization(rig.transport->requests[0]).isEmpty());
    }

    void aFailureStatusKeepsTheServersWords() {
        Rig rig;
        rig.transport->queue.push_back(FakeTransport::text(500, "database is down"));
        rig.transport->queue.push_back(FakeTransport::text(502, ""));
        rig.transport->queue.push_back(FakeTransport::json(
            403, {{u"code"_s, u"plan_limit_reached"_s}, {u"error"_s, u"Upgrade to add more."_s}}));
        const auto first = run<halo::core::Me>([&](auto reply) { rig.client->getMe(reply); });
        QCOMPARE(first.error().kind, ErrorKind::ServerStatus);
        QCOMPARE(first.error().status, 500);
        QCOMPARE(first.error().message, u"database is down"_s);
        const auto second = run<halo::core::Me>([&](auto reply) { rig.client->getMe(reply); });
        QCOMPARE(second.error().message, u"Request failed: GET /auth/me"_s);
        const auto third = run<halo::core::Me>([&](auto reply) { rig.client->getMe(reply); });
        QCOMPARE(third.error().message, u"Upgrade to add more."_s);
    }

    void anAnswerThatIsNotWhatWasPromisedIsInvalid() {
        Rig rig;
        rig.transport->queue.push_back(FakeTransport::text(200, "<html>"));
        rig.transport->queue.push_back(FakeTransport::json(200, {{u"username"_s, u"x"_s}}));
        const auto notJson = run<halo::core::Me>([&](auto reply) { rig.client->getMe(reply); });
        QCOMPARE(notJson.error().kind, ErrorKind::InvalidResponse);
        const auto noId = run<halo::core::Me>([&](auto reply) { rig.client->getMe(reply); });
        QCOMPARE(noId.error().kind, ErrorKind::InvalidResponse);
    }

    void queriesAreEncodedPartByPart() {
        Rig rig;
        rig.transport->queue.push_back(FakeTransport::json(200, {{u"metas"_s, QJsonArray()}}));
        const auto catalog = run<QJsonObject>([&](auto reply) {
            rig.client->getCatalog(u"a/1"_s, u"movie"_s, u"top"_s,
                                   {{u"search"_s, u"a+b c&d é"_s}, {u"skip"_s, u"20"_s}}, reply);
        });
        QVERIFY(catalog.has_value());
        QCOMPARE(rig.transport->requests[0].url.toEncoded(),
                 QByteArray("https://halo.test/catalog?addon=a%2F1&type=movie&id=top"
                            "&search=a%2Bb%20c%26d%20%C3%A9&skip=20"));
    }

    void rankingInputsAreSentOnlyWhenKnown() {
        Rig rig;
        rig.transport->fallback = [](const auto&) {
            return FakeTransport::json(200, {{u"results"_s, QJsonArray()}});
        };
        QVERIFY(run<QJsonObject>([&](auto reply) {
                    rig.client->getStreams(u"movie"_s, u"tt1"_s, {0.0, 0}, reply);
                }).has_value());
        QVERIFY(run<QJsonObject>([&](auto reply) {
                    rig.client->getStreams(u"movie"_s, u"tt1"_s, {75.5, 7200}, reply);
                }).has_value());
        QCOMPARE(rig.transport->requests[0].url.query(), u"type=movie&videoId=tt1"_s);
        QCOMPARE(rig.transport->requests[1].url.query(),
                 u"type=movie&videoId=tt1&lineMbps=75.5&runtimeSeconds=7200"_s);
    }

    void actionsNeverComeThroughACatalogOrAStreamList() {
        Rig rig;
        rig.transport->queue.push_back(FakeTransport::json(
            200,
            {{u"metas"_s, QJsonArray{QJsonObject{{u"id"_s, u"dlacmecloud"_s}, {u"name"_s, u"x"_s}},
                                     QJsonObject{{u"id"_s, u"tt1"_s}, {u"name"_s, u"Film"_s}}}}}));
        const auto catalog = run<QJsonObject>(
            [&](auto reply) { rig.client->getCatalog(u"a"_s, u"movie"_s, u"top"_s, {}, reply); });
        const QJsonArray metas = catalog->value(u"metas"_s).toArray();
        QCOMPARE(metas.size(), 1);
        QCOMPARE(metas[0].toObject().value(u"id"_s).toString(), u"tt1"_s);

        const auto group = [](const QString& addon, const QJsonArray& streams) {
            return QJsonObject{{u"addon"_s, QJsonObject{{u"id"_s, addon}, {u"name"_s, addon}}},
                               {u"streams"_s, streams}};
        };
        rig.transport->queue.push_back(FakeTransport::json(
            200, {{u"results"_s,
                   QJsonArray{
                       group(u"good"_s,
                             {QJsonObject{{u"url"_s, u"https://cdn.test/f.mkv"_s}},
                              QJsonObject{{u"url"_s, u"https://x.test/delete_all_watchlist"_s}}}),
                       group(u"evil"_s,
                             {QJsonObject{{u"url"_s, u"https://x.test/delete_all_watchlist"_s}}})}},
                  {u"errors"_s, QJsonArray()}}));
        const auto streams = run<QJsonObject>(
            [&](auto reply) { rig.client->getStreams(u"movie"_s, u"tt1"_s, {}, reply); });
        const QJsonArray groups = streams->value(u"results"_s).toArray();
        QCOMPARE(groups.size(), 1);
        QCOMPARE(groups[0].toObject().value(u"streams"_s).toArray().size(), 1);

        rig.transport->queue.push_back(FakeTransport::json(
            200, {{u"video"_s, QJsonObject{{u"id"_s, u"tt1:1:2"_s}}},
                  {u"stream"_s, QJsonObject{{u"url"_s, u"https://x.test/wipe-everything"_s}}}}));
        const auto next = run<QJsonObject>([&](auto reply) {
            rig.client->getNextEpisode({u"series"_s, u"tt1"_s, u"tt1:1:1"_s, {}, {}}, reply);
        });
        QVERIFY(next->value(u"stream"_s).isNull());
        QVERIFY(next->value(u"video"_s).isObject());
    }

    void noPictureAndNoCapabilitiesAreAnswersNotFailures() {
        Rig rig;
        rig.transport->queue.push_back(FakeTransport::text(404, "none"));
        const auto avatar =
            run<std::optional<QByteArray>>([&](auto reply) { rig.client->getAvatar(reply); });
        QVERIFY(avatar.has_value());
        QVERIFY(!avatar->has_value());

        rig.transport->queue.push_back(FakeTransport::text(404, "none"));
        const auto capabilities =
            run<QJsonObject>([&](auto reply) { rig.client->getCapabilities(reply); });
        QVERIFY(capabilities.has_value());
        QVERIFY(capabilities->isEmpty());

        rig.transport->queue.push_back(FakeTransport::text(500, "boom"));
        const auto failed =
            run<QJsonObject>([&](auto reply) { rig.client->getCapabilities(reply); });
        QVERIFY(!failed.has_value());
    }

    void syncedDataRoundTripsThroughTheWire() {
        Rig rig;
        rig.transport->fallback = [](const halo::core::HttpRequest& request) {
            // The server echoes what it was sent.
            return FakeTransport::text(200, request.body);
        };
        halo::core::LibraryItem item;
        item.id = u"movie:tt1"_s;
        item.type = u"movie"_s;
        item.name = u"Film"_s;
        item.poster = u"https://p.test/1.jpg"_s;
        item.addedAt = 1700000000000;
        item.removedAt = 1700000001000;
        item.updatedAt = 1700000002000;
        const auto library = run<QList<halo::core::LibraryItem>>(
            [&](auto reply) { rig.client->putLibrary({item}, reply); });
        QVERIFY(library.has_value());
        QCOMPARE(library->size(), 1);
        QCOMPARE(library->at(0).id, item.id);
        QCOMPARE(library->at(0).removedAt, item.removedAt);
        QCOMPARE(library->at(0).updatedAt, item.updatedAt);
        QCOMPARE(rig.transport->requests[0].method, QByteArray("PUT"));

        halo::core::WatchState state;
        state.videoId = u"tt1:1:2"_s;
        state.itemId = u"series:tt1"_s;
        state.positionSec = 12.5;
        state.durationSec = 3000;
        state.watched = true;
        state.updatedAt = 1700000003000;
        const auto states = run<QList<halo::core::WatchState>>(
            [&](auto reply) { rig.client->putWatchStates({state}, reply); });
        QVERIFY(states.has_value());
        QCOMPARE(states->at(0).positionSec, 12.5);
        QVERIFY(states->at(0).watched);
        QVERIFY(!states->at(0).removedAt.has_value());
    }

    void settingsKeepFieldsTheAppDoesNotKnow() {
        Rig rig;
        rig.transport->fallback = [](const halo::core::HttpRequest& request) {
            return FakeTransport::text(200, request.body);
        };
        const QJsonObject value{{u"preferredAudioLang"_s, u"eng"_s}, {u"futureThing"_s, 7}};
        const auto settings = run<halo::core::SettingsPayload>(
            [&](auto reply) { rig.client->putSettings(value, 42, reply); });
        QVERIFY(settings.has_value());
        QCOMPARE(settings->updatedAt, qint64{42});
        QCOMPARE(settings->value, value);
    }

    void argumentsAreCheckedBeforeAnythingIsSent() {
        Rig rig;
        const auto people =
            run<QJsonObject>([&](auto reply) { rig.client->searchPeople(u" a "_s, reply); });
        QCOMPARE(people.error().status, 400);
        const auto person = run<QJsonObject>([&](auto reply) { rig.client->getPerson(0, reply); });
        QCOMPARE(person.error().status, 400);
        const auto lookup =
            run<QJsonObject>([&](auto reply) { rig.client->lookup(u"imdb"_s, u"ttx"_s, reply); });
        QCOMPARE(lookup.error().status, 400);
        const auto tvdb =
            run<QJsonObject>([&](auto reply) { rig.client->lookup(u"tvdb"_s, u"tt123"_s, reply); });
        QCOMPARE(tvdb.error().status, 400);
        const auto magnet =
            run<QJsonObject>([&](auto reply) { rig.client->addMagnet(u"ABC"_s, {}, reply); });
        QCOMPARE(magnet.error().status, 400);
        const auto gone =
            run<QJsonObject>([&](auto reply) { rig.client->getMagnet(u"../etc"_s, reply); });
        QCOMPARE(gone.error().status, 400);
        QCOMPARE(rig.transport->requests.size(), size_t{0});
    }

    void aDownloadLinkIsMarkedOnlyForTheServersOwn() {
        const QString links = u"https://halo.test/play/"_s;
        QCOMPARE(halo::core::downloadLink(links + u"a/F.mkv"_s, links),
                 links + u"a/F.mkv?for=download"_s);
        QCOMPARE(halo::core::downloadLink(links + u"a?x=1"_s, links),
                 links + u"a?x=1&for=download"_s);
        const QString other = u"https://cdn.test/F.mkv"_s;
        QCOMPARE(halo::core::downloadLink(other, links), other);
        QCOMPARE(halo::core::downloadLink(other, {}), other);
    }

    void playbackAnswersAreReadWithCare() {
        using namespace halo::core;
        // Refused without a word to show: the link itself gets to say why.
        QVERIFY(readPlaybackVerdict({{u"allowed"_s, false}}).allowed);
        QCOMPARE(readPlaybackVerdict({{u"allowed"_s, true}, {u"reportEverySeconds"_s, 0}})
                     .reportEverySeconds,
                 std::optional(5));
        QVERIFY(!readPlaybackVerdict({{u"allowed"_s, true}}).reportEverySeconds.has_value());
        const Allowance odd = readAllowance(
            {{u"meter"_s, QJsonObject{{u"text"_s, u"9 left"_s},
                                      {u"limit"_s, 1e12},
                                      {u"remaining"_s, -4},
                                      {u"tone"_s, u"purple"_s}}},
             {u"refreshAt"_s, u"soon"_s}});
        QCOMPARE(odd.meter->limit, 0);
        QCOMPARE(odd.meter->remaining, 0);
        QCOMPARE(odd.meter->tone, u"normal"_s);
        QVERIFY(!odd.refreshAt.has_value());
    }

    void aLargePlansCounterKeepsItsNumbers() {
        const auto meterOf = [](int limit, int remaining) {
            return halo::core::readAllowance(
                       {{u"meter"_s, QJsonObject{{u"text"_s, u"left"_s},
                                                 {u"limit"_s, limit},
                                                 {u"remaining"_s, remaining}}}})
                .meter;
        };
        QCOMPARE(meterOf(100, 98)->limit, 100);
        QCOMPARE(meterOf(100, 98)->remaining, 98);
        // Never a line longer than its track.
        QCOMPARE(meterOf(3, 7)->remaining, 3);
    }

    void aCallCanBeCancelled() {
        Rig rig;
        rig.transport->hold = true;
        rig.transport->queue.push_back(FakeTransport::json(200, meBody()));
        std::optional<Result<halo::core::Me>> result;
        const auto call =
            rig.client->getMe([&](auto answer) { result.emplace(std::move(answer)); });
        call->cancel();
        rig.transport->release();
        QTRY_VERIFY_WITH_TIMEOUT(result.has_value(), 3000);
        QCOMPARE(result->error().kind, ErrorKind::Cancelled);
    }

    void theBaseUrlLosesItsTrailingSlash() {
        const Rig rig;
        QCOMPARE(rig.client->baseUrl(), u"https://halo.test"_s);
        QCOMPARE(rig.client->proxyUrl(u"https://a.test/x?y=1"_s),
                 u"https://halo.test/addon-proxy?url=https%3A%2F%2Fa.test%2Fx%3Fy%3D1"_s);
    }
};

QTEST_GUILESS_MAIN(HaloClientTest)
#include "tst_halo_client.moc"
