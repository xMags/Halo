#include "api/HaloClient.h"
#include "net/NetworkTransport.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QProcessEnvironment>
#include <QTest>

using halo::core::Error;
using halo::core::ErrorKind;
using halo::core::HaloClient;
using halo::core::Result;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

/// Hands out one fixed token and never refreshes: the contract test only
/// needs a signed-in client.
class FixedToken final : public halo::core::TokenProvider {
public:
    explicit FixedToken(QString token) : token_(std::move(token)) {}

    void accessToken(halo::core::TokenCallback callback) override {
        callback(std::optional<QString>(token_));
    }
    void refresh(halo::core::TokenCallback callback) override {
        callback(std::optional<QString>());
    }

private:
    QString token_;
};

/// What went wrong with `result`, for a failure message; empty when nothing did.
/// (A message argument is evaluated whether or not the check fails, so it must
/// not read the error of a result that holds a value.)
template <typename T>
QString why(const Result<T>& result) {
    return result.has_value() ? QString() : result.error().message;
}

}  // namespace

// `HaloClient` against the real API in fixture mode
// (`pnpm --filter @halo/api dev:fixtures`, admin / fixture-pass). Skipped
// with a message when that server is not running, so the suite stays green
// on a machine that never started it. `HALO_FIXTURE_URL` moves the server.
class FixtureContractTest : public QObject {
    Q_OBJECT

private:
    template <typename T, typename Start>
    static Result<T> run(Start start) {
        std::optional<Result<T>> result;
        start([&result](Result<T> answer) { result.emplace(std::move(answer)); });
        if (!QTest::qWaitFor([&result] { return result.has_value(); }, 10000)) {
            return std::unexpected(Error{ErrorKind::Network, u"no answer within 10 s"_s});
        }
        return std::move(*result);
    }

    std::shared_ptr<halo::core::NetworkTransport> transport_ =
        std::make_shared<halo::core::NetworkTransport>();
    QString server_;
    std::unique_ptr<HaloClient> client_;

private slots:
    void initTestCase() {
        server_ = QProcessEnvironment::systemEnvironment().value(u"HALO_FIXTURE_URL"_s,
                                                                 u"http://127.0.0.1:18790"_s);
        HaloClient anonymous({server_, transport_, nullptr, nullptr});
        const auto config =
            run<halo::core::AuthConfig>([&](auto reply) { anonymous.getAuthConfig(reply); });
        if (!config.has_value()) {
            QSKIP(
                qPrintable(u"the fixture server is not running at %1 (start it with "
                           u"`pnpm --filter @halo/api dev:fixtures`)"_s.arg(server_)));
        }
        QCOMPARE(config->mode, u"local"_s);

        // Sign in the way the local-mode form does.
        halo::core::HttpRequest login;
        login.method = "POST";
        login.url = QUrl(server_ + u"/auth/login"_s);
        login.headers.append(
            {QByteArrayLiteral("Content-Type"), QByteArrayLiteral("application/json")});
        login.body = QJsonDocument(QJsonObject{{u"username"_s, u"admin"_s},
                                               {u"password"_s, u"fixture-pass"_s}})
                         .toJson();
        std::optional<Result<halo::core::HttpResponse>> answer;
        const auto call = transport_->send(
            login, [&answer](auto response) { answer.emplace(std::move(response)); });
        QVERIFY(QTest::qWaitFor([&answer] { return answer.has_value(); }, 10000));
        QVERIFY(answer->has_value());
        QCOMPARE((*answer)->status, 200);
        const QString token =
            QJsonDocument::fromJson((*answer)->body).object().value(u"token"_s).toString();
        QVERIFY(!token.isEmpty());

        client_ = std::make_unique<HaloClient>(
            HaloClient::Options{server_, transport_, std::make_shared<FixedToken>(token), nullptr});
    }

    void theAccountIsTheAdmin() {
        const auto me = run<halo::core::Me>([&](auto reply) { client_->getMe(reply); });
        QVERIFY2(me.has_value(), qPrintable(why(me)));
        QCOMPARE(me->username, u"admin"_s);
        QVERIFY(me->isAdmin);
        QVERIFY(me->createdAt > 0);
    }

    void addonsAreListedWithTheirManifests() {
        const auto addons =
            run<halo::core::AddonsResponse>([&](auto reply) { client_->getAddons(reply); });
        QVERIFY2(addons.has_value(), qPrintable(why(addons)));
        QVERIFY(addons->global.size() + addons->user.size() >= 4);
        QVERIFY(!addons->global.isEmpty());
        QCOMPARE(addons->global.at(0).id, u"fixture-catalogs"_s);
        QVERIFY(addons->global.at(0).manifest.contains(u"catalogs"_s));
    }

    void aCatalogAndATitleResolve() {
        const auto catalog = run<QJsonObject>([&](auto reply) {
            client_->getCatalog(u"fixture-catalogs"_s, u"movie"_s, u"top"_s, {}, reply);
        });
        QVERIFY2(catalog.has_value(), qPrintable(why(catalog)));
        QVERIFY(!catalog->value(u"metas"_s).toArray().isEmpty());

        const auto meta = run<QJsonObject>(
            [&](auto reply) { client_->getMeta(u"movie"_s, u"tt0133093"_s, reply); });
        QVERIFY2(meta.has_value(), qPrintable(why(meta)));
        QCOMPARE(meta->value(u"meta"_s).toObject().value(u"name"_s).toString(), u"The Matrix"_s);
    }

    void streamsComeRankedForTheDevice() {
        const auto streams = run<QJsonObject>([&](auto reply) {
            client_->getStreams(u"movie"_s, u"tt0133093"_s, {100.0, 2160, 8160}, reply);
        });
        QVERIFY2(streams.has_value(), qPrintable(why(streams)));
        const QJsonArray groups = streams->value(u"results"_s).toArray();
        QVERIFY(!groups.isEmpty());
        const QJsonObject first = groups[0].toObject().value(u"streams"_s).toArray()[0].toObject();
        QVERIFY(first.contains(u"halo"_s));
    }

    void syncedDataIsReadAndWritten() {
        const auto library =
            run<QList<halo::core::LibraryItem>>([&](auto reply) { client_->getLibrary(reply); });
        QVERIFY2(library.has_value(), qPrintable(why(library)));
        QVERIFY(!library->isEmpty());
        // The fixture's own library holds a removed item: the tombstone is read.
        const auto tombstone = std::ranges::find_if(
            *library, [](const auto& item) { return item.removedAt.has_value(); });
        QVERIFY(tombstone != library->end());

        const auto states =
            run<QList<halo::core::WatchState>>([&](auto reply) { client_->getWatchStates(reply); });
        QVERIFY2(states.has_value(), qPrintable(why(states)));
        QVERIFY(!states->isEmpty());
        QVERIFY(states->at(0).durationSec > 0);

        // A settings write comes back as the server holds it.
        const qint64 stamp = QDateTime::currentMSecsSinceEpoch();
        const auto written = run<halo::core::SettingsPayload>([&](auto reply) {
            client_->putSettings({{u"preferredAudioLang"_s, u"eng"_s}}, stamp, reply);
        });
        QVERIFY2(written.has_value(), qPrintable(why(written)));
        QCOMPARE(written->updatedAt, stamp);
        const auto read =
            run<halo::core::SettingsPayload>([&](auto reply) { client_->getSettings(reply); });
        QCOMPARE(read->value.value(u"preferredAudioLang"_s).toString(), u"eng"_s);
    }

    void capabilitiesNameWhatTheServerOffers() {
        const auto capabilities =
            run<QJsonObject>([&](auto reply) { client_->getCapabilities(reply); });
        QVERIFY2(capabilities.has_value(), qPrintable(why(capabilities)));
        QVERIFY(capabilities->value(u"people"_s).toBool());
    }

    void aBadTokenEndsTheSession() {
        int signedOut = 0;
        HaloClient stranger({server_, transport_, std::make_shared<FixedToken>(u"nonsense"_s),
                             [&signedOut] { ++signedOut; }});
        const auto me = run<halo::core::Me>([&](auto reply) { stranger.getMe(reply); });
        QVERIFY(!me.has_value());
        QCOMPARE(me.error().kind, ErrorKind::Unauthorized);
        // FixedToken's refresh answers "rejected", which is a definitive end.
        QCOMPARE(signedOut, 1);
    }
};

QTEST_GUILESS_MAIN(FixtureContractTest)
#include "tst_fixture_contract.moc"
