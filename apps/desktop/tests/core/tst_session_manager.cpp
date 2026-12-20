#include "FakeBrowser.h"
#include "FakeTransport.h"
#include "auth/SessionManager.h"

#include <QJsonDocument>
#include <QSignalSpy>
#include <QTest>
#include <QTimer>

using halo::core::MemorySecretStore;
using halo::core::Result;
using halo::core::SessionManager;
using halo::testing::FakeBrowser;
using halo::testing::FakeTransport;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

constexpr qint64 kNow = 1'800'000'000'000;
constexpr qint64 kDay = 86'400'000;
const QString kServer = u"https://halo.test"_s;

template <typename T, typename Start>
Result<T> run(Start start) {
    std::optional<Result<T>> result;
    start([&result](Result<T> answer) { result.emplace(std::move(answer)); });
    static_cast<void>(QTest::qWaitFor([&result] { return result.has_value(); }, 3000));
    return std::move(result).value();
}

/// A store whose credential service fails to read one key.
class UnreadableKeyStore final : public halo::core::SecretStore {
public:
    explicit UnreadableKeyStore(std::shared_ptr<MemorySecretStore> inner, QString unreadable)
        : inner_(std::move(inner)), unreadable_(std::move(unreadable)) {}

    [[nodiscard]] bool persistent() const override { return true; }
    void read(const QString& key, halo::core::Reply<std::optional<QByteArray>> reply) override {
        if (key == unreadable_) {
            QTimer::singleShot(0, [reply = std::move(reply)] {
                reply(std::unexpected(
                    halo::core::Error{halo::core::ErrorKind::Storage, u"refused"_s}));
            });
            return;
        }
        inner_->read(key, std::move(reply));
    }
    void write(const QString& key, const QByteArray& value,
               halo::core::Reply<std::monostate> reply) override {
        inner_->write(key, value, std::move(reply));
    }
    void remove(const QString& key, halo::core::Reply<std::monostate> reply) override {
        inner_->remove(key, std::move(reply));
    }

private:
    std::shared_ptr<MemorySecretStore> inner_;
    QString unreadable_;
};

QJsonObject tokenBody(const QString& token, qint64 expiresAt) {
    return {{u"token"_s, token}, {u"expiresAt"_s, static_cast<double>(expiresAt)}};
}

}  // namespace

class SessionManagerTest : public QObject {
    Q_OBJECT

private:
    struct Rig {
        std::shared_ptr<FakeTransport> transport = std::make_shared<FakeTransport>();
        std::shared_ptr<MemorySecretStore> store = std::make_shared<MemorySecretStore>();
        FakeBrowser browser;

        std::unique_ptr<SessionManager> manager(const QString& server = kServer) {
            return std::make_unique<SessionManager>(
                SessionManager::Options{server, transport, store, &browser, [] { return kNow; }});
        }

        /// Signs in with a local account on a fresh manager.
        std::unique_ptr<SessionManager> signedInLocally(const QString& server = kServer) {
            auto sessions = manager(server);
            transport->queue.push_back(
                FakeTransport::json(200, tokenBody(u"t1"_s, kNow + 30 * kDay)));
            const auto done = run<std::monostate>(
                [&](auto reply) { sessions->local().signIn(server, u"admin"_s, u"pw"_s, reply); });
            if (done.has_value()) {
                sessions->activate(SessionManager::Kind::Local);
            }
            transport->requests.clear();
            return sessions;
        }
    };

private slots:
    void aFreshStartHasNoSession() {
        Rig rig;
        auto sessions = rig.manager();
        QCOMPARE(sessions->state(), SessionManager::State::Starting);
        QVERIFY(!run<bool>([&](auto reply) { sessions->restore(reply); }).value());
        QCOMPARE(sessions->state(), SessionManager::State::SignedOut);
        QVERIFY(sessions->client() == nullptr);
    }

    void aSavedLocalSessionIsRestoredWithItsOwnServer() {
        Rig rig;
        {
            const auto first = rig.signedInLocally(u"https://my.own.server"_s);
            QCOMPARE(first->state(), SessionManager::State::SignedIn);
            QCOMPARE(first->serverUrl(), u"https://my.own.server"_s);
        }
        auto sessions = rig.manager();
        QVERIFY(run<bool>([&](auto reply) { sessions->restore(reply); }).value());
        QCOMPARE(sessions->state(), SessionManager::State::SignedIn);
        QCOMPARE(sessions->kind(), SessionManager::Kind::Local);
        // A local-account session keeps talking to the server it was opened on.
        QCOMPARE(sessions->serverUrl(), u"https://my.own.server"_s);
        QVERIFY(sessions->client() != nullptr);
        QCOMPARE(sessions->client()->baseUrl(), u"https://my.own.server"_s);
    }

    void aSessionSavedForAnotherServerIsForgotten() {
        Rig rig;
        // An OIDC session left by a build for another server.
        const QByteArray oidc =
            QJsonDocument(QJsonObject{{u"clientId"_s, u"c"_s},
                                      {u"tokenEndpoint"_s, u"https://idp/token"_s},
                                      {u"accessToken"_s, u"a"_s},
                                      {u"refreshToken"_s, u"r"_s},
                                      {u"expiresAt"_s, static_cast<double>(kNow + kDay)}})
                .toJson();
        QVERIFY(run<std::monostate>([&](auto reply) {
                    rig.store->write(u"session.oidc"_s, oidc, reply);
                }).has_value());
        QVERIFY(run<std::monostate>([&](auto reply) {
                    rig.store->write(u"session.server"_s, "https://another.server", reply);
                }).has_value());

        auto sessions = rig.manager();
        QVERIFY(!run<bool>([&](auto reply) { sessions->restore(reply); }).value());
        QVERIFY(!run<std::optional<QByteArray>>(
                     [&](auto reply) { rig.store->read(u"session.oidc"_s, reply); })
                     .value()
                     .has_value());
        // And this server is remembered, so the next start keeps what it saves.
        QCOMPARE(run<std::optional<QByteArray>>([&](auto reply) {
                     rig.store->read(u"session.server"_s, reply);
                 }).value(),
                 std::optional<QByteArray>(kServer.toUtf8()));
    }

    void aSingleSignOnSessionOnTheirOwnServerIsKeptWithItsServer() {
        Rig rig;
        // Saved by a sign-in to a self-hosted server, under a build whose
        // built-in server differs from this one.
        const QByteArray oidc =
            QJsonDocument(QJsonObject{{u"serverUrl"_s, u"https://media.home.example/halo"_s},
                                      {u"clientId"_s, u"halo"_s},
                                      {u"tokenEndpoint"_s, u"https://idp/token"_s},
                                      {u"accessToken"_s, u"a"_s},
                                      {u"refreshToken"_s, u"r"_s},
                                      {u"expiresAt"_s, static_cast<double>(kNow + kDay)}})
                .toJson();
        QVERIFY(run<std::monostate>([&](auto reply) {
                    rig.store->write(u"session.oidc"_s, oidc, reply);
                }).has_value());
        QVERIFY(run<std::monostate>([&](auto reply) {
                    rig.store->write(u"session.server"_s, "https://another.server", reply);
                }).has_value());

        auto sessions = rig.manager();
        QVERIFY(run<bool>([&](auto reply) { sessions->restore(reply); }).value());
        QCOMPARE(sessions->kind(), SessionManager::Kind::Oidc);
        QCOMPARE(sessions->serverUrl(), u"https://media.home.example/halo"_s);
        QVERIFY(sessions->client() != nullptr);
        QCOMPARE(sessions->client()->baseUrl(), u"https://media.home.example/halo"_s);
    }

    void aServerThatCannotBeReadForgetsNothing() {
        Rig rig;
        const QByteArray oidc =
            QJsonDocument(QJsonObject{{u"clientId"_s, u"c"_s},
                                      {u"tokenEndpoint"_s, u"https://idp/token"_s},
                                      {u"accessToken"_s, u"a"_s},
                                      {u"refreshToken"_s, u"r"_s},
                                      {u"expiresAt"_s, static_cast<double>(kNow + kDay)}})
                .toJson();
        QVERIFY(run<std::monostate>([&](auto reply) {
                    rig.store->write(u"session.oidc"_s, oidc, reply);
                }).has_value());
        const auto store = std::make_shared<UnreadableKeyStore>(rig.store, u"session.server"_s);
        SessionManager sessions(SessionManager::Options{kServer, rig.transport, store, &rig.browser,
                                                        [] { return kNow; }});
        QVERIFY(!run<bool>([&](auto reply) { sessions.restore(reply); }).value());
        QCOMPARE(sessions.state(), SessionManager::State::SignedOut);
        QCOMPARE(run<std::optional<QByteArray>>([&](auto reply) {
                     rig.store->read(u"session.oidc"_s, reply);
                 }).value(),
                 std::optional<QByteArray>(oidc));
    }

    void aSessionSavedForThisServerIsKept() {
        Rig rig;
        const QByteArray oidc =
            QJsonDocument(QJsonObject{{u"clientId"_s, u"c"_s},
                                      {u"tokenEndpoint"_s, u"https://idp/token"_s},
                                      {u"accessToken"_s, u"a"_s},
                                      {u"refreshToken"_s, u"r"_s},
                                      {u"expiresAt"_s, static_cast<double>(kNow + kDay)}})
                .toJson();
        QVERIFY(run<std::monostate>([&](auto reply) {
                    rig.store->write(u"session.oidc"_s, oidc, reply);
                }).has_value());
        QVERIFY(run<std::monostate>([&](auto reply) {
                    rig.store->write(u"session.server"_s, kServer.toUtf8(), reply);
                }).has_value());
        auto sessions = rig.manager();
        QVERIFY(run<bool>([&](auto reply) { sessions->restore(reply); }).value());
        QCOMPARE(sessions->kind(), SessionManager::Kind::Oidc);
        QCOMPARE(sessions->client()->baseUrl(), kServer);
    }

    void aRejectedSessionEndsAndIsForgotten() {
        Rig rig;
        auto sessions = rig.signedInLocally();
        QSignalSpy ended(sessions.get(), &SessionManager::sessionEnded);
        // The request is refused, the refresh is refused: the session is over.
        rig.transport->queue.push_back(FakeTransport::text(401, ""));
        rig.transport->queue.push_back(FakeTransport::text(401, ""));
        const auto library = run<QList<halo::core::LibraryItem>>(
            [&](auto reply) { sessions->client()->getLibrary(reply); });
        QVERIFY(!library.has_value());
        QTRY_COMPARE_WITH_TIMEOUT(ended.count(), 1, 3000);
        QCOMPARE(sessions->state(), SessionManager::State::SignedOut);
        QVERIFY(sessions->client() == nullptr);

        auto next = rig.manager();
        QVERIFY(!run<bool>([&](auto reply) { next->restore(reply); }).value());
    }

    void aNetworkFailureNeverEndsTheSession() {
        Rig rig;
        auto sessions = rig.signedInLocally();
        QSignalSpy ended(sessions.get(), &SessionManager::sessionEnded);
        rig.transport->queue.push_back(FakeTransport::networkFailure());
        const auto library = run<QList<halo::core::LibraryItem>>(
            [&](auto reply) { sessions->client()->getLibrary(reply); });
        QVERIFY(!library.has_value());
        QTest::qWait(50);
        QCOMPARE(ended.count(), 0);
        QCOMPARE(sessions->state(), SessionManager::State::SignedIn);
    }

    void signingOutForgetsTheSessionAndDropsTheClient() {
        Rig rig;
        auto sessions = rig.signedInLocally();
        QSignalSpy changed(sessions.get(), &SessionManager::stateChanged);
        sessions->signOut();
        QCOMPARE(sessions->state(), SessionManager::State::SignedOut);
        QCOMPARE(sessions->kind(), SessionManager::Kind::None);
        QVERIFY(sessions->client() == nullptr);
        QCOMPARE(changed.count(), 1);
        QTest::qWait(20);
        auto next = rig.manager();
        QVERIFY(!run<bool>([&](auto reply) { next->restore(reply); }).value());
    }

    void theDownloadOwnerBelongsToTheSession() {
        Rig rig;
        auto sessions = rig.signedInLocally();
        QVERIFY(sessions->downloadOwner().isEmpty());
        sessions->setDownloadOwner(u"owner-1"_s);
        QCOMPARE(sessions->downloadOwner(), u"owner-1"_s);
        QTest::qWait(20);
        auto next = rig.manager();
        QVERIFY(run<bool>([&](auto reply) { next->restore(reply); }).value());
        QCOMPARE(next->downloadOwner(), u"owner-1"_s);
    }
};

QTEST_GUILESS_MAIN(SessionManagerTest)
#include "tst_session_manager.moc"
