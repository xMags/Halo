#include "FakeBrowser.h"
#include "FakeTransport.h"
#include "auth/LoopbackListener.h"
#include "auth/OidcAuth.h"
#include "auth/Pkce.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QTcpServer>
#include <QTest>
#include <QUrlQuery>

using halo::core::AuthConfig;
using halo::core::Error;
using halo::core::ErrorKind;
using halo::core::LoopbackListener;
using halo::core::MemorySecretStore;
using halo::core::OidcAuth;
using halo::core::Result;
using halo::core::SignInFailureKind;
using halo::testing::FakeBrowser;
using halo::testing::FakeTransport;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

constexpr qint64 kNow = 1'800'000'000'000;

using Token = std::optional<QString>;

/// Waits for `done`, up to `milliseconds`; the test checks the outcome itself.
template <typename Predicate>
void waitFor(Predicate done, int milliseconds) {
    static_cast<void>(QTest::qWaitFor(done, milliseconds));
}

template <typename Result_, typename Start>
Result_ run(Start start) {
    std::optional<Result_> result;
    start([&result](Result_ answer) { result.emplace(std::move(answer)); });
    waitFor([&result] { return result.has_value(); }, 5000);
    return std::move(result).value();
}

QJsonObject discovery() {
    return {{u"authorization_endpoint"_s, u"https://idp.test/authorize/"_s},
            {u"token_endpoint"_s, u"https://idp.test/token/"_s},
            {u"revocation_endpoint"_s, u"https://idp.test/revoke/"_s},
            {u"end_session_endpoint"_s, u"https://idp.test/logout/"_s}};
}

QJsonObject tokens(const QString& access, const QString& refresh, int expiresIn = 3600) {
    return {{u"access_token"_s, access},
            {u"refresh_token"_s, refresh},
            {u"id_token"_s, u"id-token"_s},
            {u"expires_in"_s, expiresIn}};
}

AuthConfig config() {
    AuthConfig auth;
    auth.mode = u"oidc"_s;
    auth.issuer = u"https://idp.test/application/o/halo"_s;
    auth.clientId = u"halo-client"_s;
    auth.scopes = {u"openid"_s, u"profile"_s, u"offline_access"_s};
    return auth;
}

QUrlQuery formOf(const halo::core::HttpRequest& request) {
    return QUrlQuery(QString::fromUtf8(request.body));
}

}  // namespace

class OidcAuthTest : public QObject {
    Q_OBJECT

private:
    struct Rig {
        struct SignInReplyHolder {
            std::optional<halo::core::SignInResult<std::monostate>> result;
        };
        std::shared_ptr<FakeTransport> transport = std::make_shared<FakeTransport>();
        std::shared_ptr<MemorySecretStore> store = std::make_shared<MemorySecretStore>();
        FakeBrowser browser;
        qint64 now = kNow;
        OidcAuth auth{transport, store, browser, [this] { return now; }};

        Rig() {
            // The person approves: the redirect carries a code and the state back.
            browser.script = [](const QUrl& link) -> std::optional<QString> {
                const QString state = QUrlQuery(link).queryItemValue(u"state"_s);
                return u"code=the-code&state="_s + state;
            };
        }

        SignInReplyHolder signIn() {
            SignInReplyHolder holder;
            call = auth.signIn(config(), 0, {}, [&holder](auto result) {
                holder.result.emplace(std::move(result));
            });
            waitFor([&holder] { return holder.result.has_value(); }, 5000);
            return holder;
        }

        halo::core::Call call;

        /// Signs in with a token that lives an hour.
        void signedIn() {
            transport->queue.push_back(FakeTransport::json(200, discovery()));
            transport->queue.push_back(FakeTransport::json(200, tokens(u"a1"_s, u"r1"_s)));
            const auto holder = signIn();
            QVERIFY(holder.result.has_value() && holder.result->has_value());
            transport->requests.clear();
            browser.opened.clear();
        }
    };

private slots:
    void pkceFollowsRfc7636() {
        // The worked example of RFC 7636, appendix B.
        QCOMPARE(halo::core::pkceChallenge(u"dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk"_s),
                 u"E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM"_s);
    }

    void randomTokensAreLongUniqueAndUrlSafe() {
        const QString first = halo::core::randomToken();
        QCOMPARE(first.size(), 43);
        QVERIFY(!first.contains(u'+') && !first.contains(u'/') && !first.contains(u'='));
        QVERIFY(first != halo::core::randomToken());
    }

    void signingInRunsThePkceFlowThroughTheBrowser() {
        Rig rig;
        rig.transport->queue.push_back(FakeTransport::json(200, discovery()));
        rig.transport->queue.push_back(FakeTransport::json(200, tokens(u"a1"_s, u"r1"_s)));
        QString openedLink;
        const auto holder = [&] {
            Rig::SignInReplyHolder h;
            rig.call = rig.auth.signIn(
                config(), 0, [&openedLink](QString link) { openedLink = link; },
                [&h](auto result) { h.result.emplace(std::move(result)); });
            waitFor([&h] { return h.result.has_value(); }, 5000);
            return h;
        }();
        QVERIFY(holder.result.has_value());
        QVERIFY(holder.result->has_value());

        QCOMPARE(rig.transport->requests[0].url.toString(),
                 u"https://idp.test/application/o/halo/.well-known/openid-configuration"_s);
        QCOMPARE(rig.browser.opened.size(), size_t{1});
        QCOMPARE(openedLink, QString::fromLatin1(rig.browser.opened[0].toEncoded()));

        const QUrlQuery link(rig.browser.opened[0]);
        QCOMPARE(rig.browser.opened[0].toString().left(28), u"https://idp.test/authorize/?"_s);
        QCOMPARE(link.queryItemValue(u"response_type"_s), u"code"_s);
        QCOMPARE(link.queryItemValue(u"client_id"_s), u"halo-client"_s);
        QCOMPARE(link.queryItemValue(u"code_challenge_method"_s), u"S256"_s);
        QVERIFY(QString::fromLatin1(rig.browser.opened[0].toEncoded()).contains(
            u"scope=openid%20profile%20offline_access"_s));
        QVERIFY(link.queryItemValue(u"redirect_uri"_s, QUrl::FullyDecoded)
                    .startsWith(u"http://127.0.0.1:"_s));

        // The code is redeemed with the verifier whose challenge went out.
        const auto& exchange = rig.transport->requests[1];
        QCOMPARE(exchange.url.toString(), u"https://idp.test/token/"_s);
        const QUrlQuery form = formOf(exchange);
        QCOMPARE(form.queryItemValue(u"grant_type"_s), u"authorization_code"_s);
        QCOMPARE(form.queryItemValue(u"code"_s), u"the-code"_s);
        QCOMPARE(halo::core::pkceChallenge(form.queryItemValue(u"code_verifier"_s)),
                 link.queryItemValue(u"code_challenge"_s));
        QCOMPARE(form.queryItemValue(u"redirect_uri"_s, QUrl::FullyDecoded),
                 link.queryItemValue(u"redirect_uri"_s, QUrl::FullyDecoded));

        QCOMPARE(rig.auth.session()->accessToken, u"a1"_s);
        QCOMPARE(rig.auth.session()->refreshToken, u"r1"_s);
        QCOMPARE(rig.auth.session()->expiresAt, kNow + 3'600'000);
        // The browser was shown the signed-in page.
        QTRY_VERIFY_WITH_TIMEOUT(rig.browser.lastPage.contains("signed in"), 3000);

        OidcAuth next(rig.transport, rig.store, rig.browser, [&rig] { return rig.now; });
        QVERIFY(run<Result<bool>>([&](auto reply) { next.restore(reply); }).value());
        QCOMPARE(next.session()->refreshToken, u"r1"_s);
        QCOMPARE(next.session()->tokenEndpoint, u"https://idp.test/token/"_s);
    }

    void aDeclinedSignInIsReportedAsDeclined() {
        Rig rig;
        rig.transport->queue.push_back(FakeTransport::json(200, discovery()));
        rig.browser.script = [](const QUrl&) -> std::optional<QString> {
            return u"error=access_denied&error_description=No%20thanks"_s;
        };
        const auto holder = rig.signIn();
        QCOMPARE(holder.result->error().kind, SignInFailureKind::Declined);
        QCOMPARE(holder.result->error().message, u"No thanks"_s);
        QVERIFY(!rig.auth.session().has_value());
        // The tab says it did not finish, and repeats nothing the request carried.
        QTRY_VERIFY_WITH_TIMEOUT(rig.browser.lastPage.contains("didn’t finish"), 3000);
        QVERIFY(!rig.browser.lastPage.contains("No%20thanks"));
        QVERIFY(!rig.browser.lastPage.contains("access_denied"));
    }

    void aStateThatDoesNotMatchIsRefused() {
        Rig rig;
        rig.transport->queue.push_back(FakeTransport::json(200, discovery()));
        rig.browser.script = [](const QUrl&) -> std::optional<QString> {
            return u"code=c&state=someone-elses"_s;
        };
        const auto holder = rig.signIn();
        QCOMPARE(holder.result->error().kind, SignInFailureKind::Unreachable);
        QVERIFY(holder.result->error().message.contains(u"state mismatch"_s));
        // No code was ever redeemed.
        QCOMPARE(rig.transport->requests.size(), size_t{1});
    }

    void aDiscoveryDocumentWithoutEndpointsIsRefused() {
        Rig rig;
        rig.transport->queue.push_back(
            FakeTransport::json(200, {{u"token_endpoint"_s, u"https://idp.test/token/"_s}}));
        const auto holder = rig.signIn();
        QCOMPARE(holder.result->error().kind, SignInFailureKind::Unreachable);
        QCOMPARE(rig.browser.opened.size(), size_t{0});

        rig.transport->queue.push_back(FakeTransport::text(503, ""));
        QCOMPARE(rig.signIn().result->error().kind, SignInFailureKind::Unreachable);
        rig.transport->queue.push_back(FakeTransport::networkFailure());
        QCOMPARE(rig.signIn().result->error().kind, SignInFailureKind::Unreachable);
    }

    void aBrowserThatWillNotOpenFreesThePortAtOnce() {
        Rig rig;
        rig.transport->queue.push_back(FakeTransport::json(200, discovery()));
        rig.browser.accepts = false;
        const auto holder = rig.signIn();
        QCOMPARE(holder.result->error().kind, SignInFailureKind::Unreachable);
        // Nothing is left listening: the redirect port can be taken again.
        const QString redirect = QUrlQuery(rig.browser.opened.at(0))
                                     .queryItemValue(u"redirect_uri"_s, QUrl::FullyDecoded);
        QTcpServer probe;
        QVERIFY(probe.listen(QHostAddress::LocalHost, QUrl(redirect).port()));
    }

    void aCodeRedeemedTooLateReadsAsExpired() {
        Rig rig;
        rig.transport->queue.push_back(FakeTransport::json(200, discovery()));
        rig.transport->queue.push_back(FakeTransport::json(
            400,
            {{u"error"_s, u"invalid_grant"_s}, {u"error_description"_s, u"Code is expired"_s}}));
        QCOMPARE(rig.signIn().result->error().kind, SignInFailureKind::Expired);

        rig.transport->queue.push_back(FakeTransport::json(200, discovery()));
        rig.transport->queue.push_back(
            FakeTransport::json(401, {{u"error"_s, u"invalid_client"_s}}));
        const auto refused = rig.signIn();
        QCOMPARE(refused.result->error().kind, SignInFailureKind::Refused);
        QCOMPARE(refused.result->error().message, u"invalid_client"_s);
    }

    void aSignInThePersonNeverFinishesCanBeCancelled() {
        Rig rig;
        rig.transport->queue.push_back(FakeTransport::json(200, discovery()));
        rig.browser.script = nullptr;
        Rig::SignInReplyHolder holder;
        rig.call = rig.auth.signIn(
            config(), 0, {}, [&holder](auto result) { holder.result.emplace(std::move(result)); });
        QTRY_VERIFY_WITH_TIMEOUT(!rig.browser.opened.empty(), 3000);
        rig.call->cancel();
        QTRY_VERIFY_WITH_TIMEOUT(holder.result.has_value(), 3000);
        QCOMPARE(holder.result->error().kind, SignInFailureKind::Cancelled);
    }

    void aStaleAccessTokenIsRefreshedAndTheRefreshTokenRotates() {
        Rig rig;
        rig.signedIn();
        rig.now += 3'600'000;
        rig.transport->queue.push_back(FakeTransport::json(200, tokens(u"a2"_s, u"r2"_s)));
        const auto token = run<Result<Token>>([&](auto reply) { rig.auth.accessToken(reply); });
        QCOMPARE(token.value(), Token(u"a2"_s));
        const auto form = formOf(rig.transport->requests.at(0));
        QCOMPARE(form.queryItemValue(u"grant_type"_s), u"refresh_token"_s);
        QCOMPARE(form.queryItemValue(u"refresh_token"_s), u"r1"_s);
        QCOMPARE(rig.auth.session()->refreshToken, u"r2"_s);
    }

    void aFreshAccessTokenNeedsNoRequest() {
        Rig rig;
        rig.signedIn();
        const auto token = run<Result<Token>>([&](auto reply) { rig.auth.accessToken(reply); });
        QCOMPARE(token.value(), Token(u"a1"_s));
        QCOMPARE(rig.transport->requests.size(), size_t{0});
    }

    void aRefreshWithoutANewRefreshTokenKeepsTheOld() {
        Rig rig;
        rig.signedIn();
        rig.transport->queue.push_back(
            FakeTransport::json(200, {{u"access_token"_s, u"a2"_s}, {u"expires_in"_s, 60}}));
        QVERIFY(run<Result<Token>>([&](auto reply) { rig.auth.refresh(reply); }).has_value());
        QCOMPARE(rig.auth.session()->refreshToken, u"r1"_s);
        QCOMPARE(rig.auth.session()->idToken, u"id-token"_s);
    }

    void aMissingLifetimeCountsAsStale() {
        Rig rig;
        rig.signedIn();
        rig.transport->queue.push_back(FakeTransport::json(
            200, {{u"access_token"_s, u"a2"_s}, {u"refresh_token"_s, u"r2"_s}}));
        QVERIFY(run<Result<Token>>([&](auto reply) { rig.auth.refresh(reply); }).has_value());
        QCOMPARE(rig.auth.session()->expiresAt, qint64{0});
        rig.transport->queue.push_back(FakeTransport::json(200, tokens(u"a3"_s, u"r3"_s)));
        QCOMPARE(run<Result<Token>>([&](auto reply) { rig.auth.accessToken(reply); }).value(),
                 Token(u"a3"_s));
    }

    void aRevokedRefreshTokenEndsTheSession() {
        Rig rig;
        rig.signedIn();
        rig.transport->queue.push_back(
            FakeTransport::json(400, {{u"error"_s, u"invalid_grant"_s}}));
        const auto token = run<Result<Token>>([&](auto reply) { rig.auth.refresh(reply); });
        QVERIFY(token.has_value());
        QVERIFY(!token->has_value());
        QVERIFY(!rig.auth.session().has_value());
        OidcAuth next(rig.transport, rig.store, rig.browser, [&rig] { return rig.now; });
        QVERIFY(!run<Result<bool>>([&](auto reply) { next.restore(reply); }).value());
    }

    void otherFailuresNeverEndTheSession() {
        Rig rig;
        rig.signedIn();
        rig.transport->queue.push_back(FakeTransport::networkFailure());
        rig.transport->queue.push_back(FakeTransport::json(500, {{u"error"_s, u"server_error"_s}}));
        rig.transport->queue.push_back(FakeTransport::text(502, "<html>"));
        for (int i = 0; i < 3; ++i) {
            const auto token = run<Result<Token>>([&](auto reply) { rig.auth.refresh(reply); });
            QVERIFY(!token.has_value());
            QVERIFY(rig.auth.session().has_value());
        }
    }

    void concurrentRefreshesShareOneRequest() {
        Rig rig;
        rig.signedIn();
        rig.transport->hold = true;
        rig.transport->queue.push_back(FakeTransport::json(200, tokens(u"a2"_s, u"r2"_s)));
        std::vector<Token> answers;
        for (int i = 0; i < 3; ++i) {
            rig.auth.refresh(
                [&answers](Result<Token> answer) { answers.push_back(answer.value()); });
        }
        rig.transport->release();
        QTRY_COMPARE_WITH_TIMEOUT(answers.size(), size_t{3}, 3000);
        QCOMPARE(rig.transport->requests.size(), size_t{1});
    }

    void aRefreshInFlightAtSignOutIsCancelledAndItsAnswerDropped() {
        Rig rig;
        rig.signedIn();
        rig.transport->hold = true;
        rig.transport->queue.push_back(FakeTransport::json(200, tokens(u"a2"_s, u"r2"_s)));
        std::vector<Result<Token>> answers;
        rig.auth.refresh([&answers](Result<Token> answer) { answers.push_back(std::move(answer)); });
        rig.auth.clear([](Result<std::monostate>) {});
        QCOMPARE(answers.size(), size_t{1});
        QCOMPARE(answers.front().error().kind, ErrorKind::Cancelled);
        rig.transport->release();
        QTest::qWait(50);
        QCOMPARE(answers.size(), size_t{1});
        QVERIFY(!rig.auth.session().has_value());
    }

    void signingOutRevokesAndEndsTheBrowserSession() {
        Rig rig;
        rig.signedIn();
        const auto done = run<Result<std::monostate>>([&](auto reply) { rig.auth.signOut(reply); });
        QVERIFY(done.has_value());
        QVERIFY(!rig.auth.session().has_value());

        QTRY_COMPARE_WITH_TIMEOUT(rig.transport->requests.size(), size_t{1}, 3000);
        QCOMPARE(rig.transport->requests[0].url.toString(), u"https://idp.test/revoke/"_s);
        const auto form = formOf(rig.transport->requests[0]);
        QCOMPARE(form.queryItemValue(u"token"_s), u"r1"_s);
        QCOMPARE(form.queryItemValue(u"token_type_hint"_s), u"refresh_token"_s);
        QCOMPARE(rig.browser.opened.size(), size_t{1});
        QCOMPARE(rig.browser.opened[0].toString(),
                 u"https://idp.test/logout/?id_token_hint=id-token"_s);
    }

    void callbackPagesFollowTheOutcome() {
        const QByteArray ok = LoopbackListener::callbackPage(u"code=abc&state=xyz"_s);
        QVERIFY(ok.contains("You’re signed in"));
        QVERIFY(!ok.contains("{{"));
        const QByteArray failed = LoopbackListener::callbackPage(
            u"error=access_denied&error_description=%3Cscript%3E&state=xyz"_s);
        QVERIFY(failed.contains("didn’t finish"));
        QVERIFY(!failed.contains("access_denied"));
        QVERIFY(!failed.contains("script%3E"));
        // Only the error key counts.
        QVERIFY(
            LoopbackListener::callbackPage(u"code=error_x&state=s"_s).contains("You’re signed in"));
    }

    void theListenerIgnoresFaviconsAndAnswersTheCancelRoute() {
        LoopbackListener listener(0);
        QVERIFY(listener.listen().has_value());
        std::optional<halo::core::SignInResult<LoopbackListener::Params>> outcome;
        listener.wait([&outcome](auto result) { outcome.emplace(std::move(result)); });
        QNetworkAccessManager manager;
        const QUrl base(listener.redirectUri());
        QNetworkReply* const favicon = manager.get(
            QNetworkRequest(QUrl(u"http://127.0.0.1:%1/favicon.ico"_s.arg(base.port()))));
        QVERIFY(QTest::qWaitFor([favicon] { return favicon->isFinished(); }, 3000));
        QCOMPARE(favicon->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(), 404);
        QVERIFY(!outcome.has_value());
        QNetworkReply* const cancel =
            manager.get(QNetworkRequest(QUrl(u"http://127.0.0.1:%1/cancel"_s.arg(base.port()))));
        QVERIFY(QTest::qWaitFor([&outcome] { return outcome.has_value(); }, 3000));
        QCOMPARE(outcome->error().kind, SignInFailureKind::Cancelled);
        static_cast<void>(cancel);
    }
};

QTEST_GUILESS_MAIN(OidcAuthTest)
#include "tst_oidc_auth.moc"
