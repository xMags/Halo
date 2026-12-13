#include "FakeTransport.h"
#include "auth/LocalAuth.h"

#include <QJsonDocument>
#include <QTest>

using halo::core::Error;
using halo::core::ErrorKind;
using halo::core::LocalAuth;
using halo::core::MemorySecretStore;
using halo::core::Result;
using halo::testing::FakeTransport;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

constexpr qint64 kDay = 86'400'000;
constexpr qint64 kNow = 1'800'000'000'000;

QJsonObject tokenBody(const QString& token, qint64 expiresAt) {
    return {{u"token"_s, token}, {u"expiresAt"_s, static_cast<double>(expiresAt)}};
}

template <typename T, typename Start>
Result<T> run(Start start) {
    std::optional<Result<T>> result;
    start([&result](Result<T> answer) { result.emplace(std::move(answer)); });
    if (!QTest::qWaitFor([&result] { return result.has_value(); }, 3000)) {
        return std::unexpected(Error{ErrorKind::Network, u"no answer within 3 s"_s});
    }
    return std::move(*result);
}

using Token = std::optional<QString>;

}  // namespace

class LocalAuthTest : public QObject {
    Q_OBJECT

private:
    struct Rig {
        std::shared_ptr<FakeTransport> transport = std::make_shared<FakeTransport>();
        std::shared_ptr<MemorySecretStore> store = std::make_shared<MemorySecretStore>();
        qint64 now = kNow;
        LocalAuth auth{transport, store, [this] { return now; }};

        /// Signs in, with a token that expires in `lifetime`.
        void signedIn(qint64 lifetime) {
            transport->queue.push_back(
                FakeTransport::json(200, tokenBody(u"t1"_s, now + lifetime)));
            const auto done = run<std::monostate>([&](auto reply) {
                auth.signIn(u"https://halo.test"_s, u"admin"_s, u"pw"_s, reply);
            });
            QVERIFY(done.has_value());
            transport->requests.clear();
        }
    };

private slots:
    void signingInKeepsTheSessionAndSavesIt() {
        Rig rig;
        rig.transport->queue.push_back(
            FakeTransport::json(200, tokenBody(u"t1"_s, kNow + 30 * kDay)));
        const auto done = run<std::monostate>([&](auto reply) {
            rig.auth.signIn(u"https://halo.test"_s, u"admin"_s, u"pw"_s, reply);
        });
        QVERIFY(done.has_value());
        QCOMPARE(rig.auth.session()->token, u"t1"_s);
        QCOMPARE(rig.auth.session()->serverUrl, u"https://halo.test"_s);

        const auto& request = rig.transport->requests.at(0);
        QCOMPARE(request.method, QByteArray("POST"));
        QCOMPARE(request.url.toString(), u"https://halo.test/auth/login"_s);
        QCOMPARE(QJsonDocument::fromJson(request.body).object().value(u"password"_s).toString(),
                 u"pw"_s);

        // A new start finds it again.
        LocalAuth next(rig.transport, rig.store, [&rig] { return rig.now; });
        const auto restored = run<bool>([&](auto reply) { next.restore(reply); });
        QVERIFY(restored.value());
        QCOMPARE(next.session()->token, u"t1"_s);
        QCOMPARE(next.session()->serverUrl, u"https://halo.test"_s);
    }

    void aFailedSignInSaysWhyAndKeepsNothing() {
        Rig rig;
        rig.transport->queue.push_back(
            FakeTransport::json(401, {{u"error"_s, u"Invalid credentials"_s}}));
        rig.transport->queue.push_back(FakeTransport::text(429, ""));
        rig.transport->queue.push_back(FakeTransport::networkFailure());
        rig.transport->queue.push_back(FakeTransport::json(200, {{u"nothing"_s, 1}}));
        const auto signIn = [&](auto reply) {
            rig.auth.signIn(u"https://halo.test"_s, u"admin"_s, u"pw"_s, reply);
        };
        const auto wrong = run<std::monostate>(signIn);
        QCOMPARE(wrong.error().status, 401);
        QCOMPARE(wrong.error().message, u"Invalid credentials"_s);
        QCOMPARE(run<std::monostate>(signIn).error().status, 429);
        const auto offline = run<std::monostate>(signIn);
        QCOMPARE(offline.error().kind, ErrorKind::Network);
        QCOMPARE(offline.error().status, 0);
        QVERIFY(!run<std::monostate>(signIn).has_value());
        QVERIFY(!rig.auth.session().has_value());
    }

    void aFreshTokenIsHandedOutWithoutAskingTheServer() {
        Rig rig;
        rig.signedIn(30 * kDay);
        const auto token = run<Token>([&](auto reply) { rig.auth.accessToken(reply); });
        QCOMPARE(token.value(), Token(u"t1"_s));
        QCOMPARE(rig.transport->requests.size(), size_t{0});
    }

    void aTokenInItsLastHalfIsRenewedOnUse() {
        Rig rig;
        rig.signedIn(10 * kDay);
        rig.transport->queue.push_back(
            FakeTransport::json(200, tokenBody(u"t2"_s, kNow + 30 * kDay)));
        const auto token = run<Token>([&](auto reply) { rig.auth.accessToken(reply); });
        QCOMPARE(token.value(), Token(u"t2"_s));
        const auto& request = rig.transport->requests.at(0);
        QCOMPARE(request.url.toString(), u"https://halo.test/auth/refresh"_s);
        QCOMPARE(request.headers.last().second, QByteArray("Bearer t1"));
        QCOMPARE(rig.auth.session()->expiresAt, kNow + 30 * kDay);
    }

    void aRenewalThatFailsKeepsTheStillGoodToken() {
        Rig rig;
        rig.signedIn(10 * kDay);
        rig.transport->queue.push_back(FakeTransport::networkFailure());
        const auto token = run<Token>([&](auto reply) { rig.auth.accessToken(reply); });
        QCOMPARE(token.value(), Token(u"t1"_s));
        QVERIFY(rig.auth.session().has_value());
    }

    void aTokenAboutToExpireMustBeRenewed() {
        Rig rig;
        rig.signedIn(30'000);
        rig.transport->queue.push_back(FakeTransport::networkFailure());
        const auto token = run<Token>([&](auto reply) { rig.auth.accessToken(reply); });
        QVERIFY(!token.has_value());
        QCOMPARE(token.error().kind, ErrorKind::Network);
        // Offline never ends the session.
        QVERIFY(rig.auth.session().has_value());
    }

    void aRefusedRefreshEndsTheSessionEverywhere() {
        Rig rig;
        rig.signedIn(10 * kDay);
        rig.transport->queue.push_back(FakeTransport::text(401, ""));
        const auto token = run<Token>([&](auto reply) { rig.auth.refresh(reply); });
        QVERIFY(token.has_value());
        QVERIFY(!token->has_value());
        QVERIFY(!rig.auth.session().has_value());

        LocalAuth next(rig.transport, rig.store, [&rig] { return rig.now; });
        QVERIFY(!run<bool>([&](auto reply) { next.restore(reply); }).value());
    }

    void aServerErrorOnRefreshIsNotAVerdict() {
        Rig rig;
        rig.signedIn(10 * kDay);
        rig.transport->queue.push_back(FakeTransport::text(503, "down"));
        const auto token = run<Token>([&](auto reply) { rig.auth.refresh(reply); });
        QVERIFY(!token.has_value());
        QCOMPARE(token.error().status, 503);
        QVERIFY(rig.auth.session().has_value());
    }

    void concurrentRefreshesShareOneRequest() {
        Rig rig;
        rig.signedIn(10 * kDay);
        rig.transport->hold = true;
        rig.transport->queue.push_back(
            FakeTransport::json(200, tokenBody(u"t2"_s, kNow + 30 * kDay)));
        std::vector<Token> answers;
        for (int i = 0; i < 3; ++i) {
            rig.auth.refresh(
                [&answers](Result<Token> answer) { answers.push_back(answer.value()); });
        }
        rig.transport->release();
        QTRY_COMPARE_WITH_TIMEOUT(answers.size(), size_t{3}, 3000);
        QCOMPARE(rig.transport->requests.size(), size_t{1});
        for (const Token& answer : answers) {
            QCOMPARE(answer, Token(u"t2"_s));
        }
    }

    void aLateAnswerNeverBringsBackASessionThatEnded() {
        Rig rig;
        rig.signedIn(10 * kDay);
        rig.transport->hold = true;
        rig.transport->queue.push_back(
            FakeTransport::json(200, tokenBody(u"t2"_s, kNow + 30 * kDay)));
        std::vector<Result<Token>> answers;
        rig.auth.refresh([&answers](Result<Token> result) { answers.push_back(std::move(result)); });
        const auto signedOut = run<std::monostate>([&](auto reply) { rig.auth.signOut(reply); });
        QVERIFY(signedOut.has_value());
        // The waiter asked for the ended session: it is told so at once, and
        // never handed whatever token comes next.
        QCOMPARE(answers.size(), size_t{1});
        QCOMPARE(answers.front().error().kind, ErrorKind::Cancelled);
        rig.transport->release();
        QTest::qWait(50);
        QVERIFY(!rig.auth.session().has_value());
        QCOMPARE(answers.size(), size_t{1});
    }

    void withoutASessionThereIsNoToken() {
        Rig rig;
        QVERIFY(!run<Token>([&](auto reply) { rig.auth.accessToken(reply); }).value().has_value());
        QVERIFY(!run<Token>([&](auto reply) { rig.auth.refresh(reply); }).value().has_value());
        QCOMPARE(rig.transport->requests.size(), size_t{0});
    }

    void theDownloadOwnerSurvivesARestart() {
        Rig rig;
        rig.signedIn(30 * kDay);
        rig.auth.setDownloadOwner(u"owner-1"_s);
        QTest::qWait(20);
        LocalAuth next(rig.transport, rig.store, [&rig] { return rig.now; });
        QVERIFY(run<bool>([&](auto reply) { next.restore(reply); }).value());
        QCOMPARE(next.session()->downloadOwner, u"owner-1"_s);
    }
};

QTEST_GUILESS_MAIN(LocalAuthTest)
#include "tst_local_auth.moc"
