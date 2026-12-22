#include "FakeBrowser.h"
#include "FakeTransport.h"
#include "auth/AppSession.h"
#include "auth/SignInController.h"

#include <QJsonArray>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QUrlQuery>

using halo::app::AppSession;
using halo::app::SignInController;
using halo::core::MemorySecretStore;
using halo::core::SessionManager;
using halo::testing::FakeBrowser;
using halo::testing::FakeTransport;
using Step = SignInController::Step;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

constexpr qint64 kNow = 1'800'000'000'000;

QJsonObject token() {
    return {{u"token"_s, u"t1"_s}, {u"expiresAt"_s, static_cast<double>(kNow + 30 * 86'400'000LL)}};
}

QJsonObject me() {
    return {{u"id"_s, u"u1"_s},
            {u"username"_s, u"kenneth"_s},
            {u"isAdmin"_s, false},
            {u"createdAt"_s, 1}};
}

}  // namespace

class SignInControllerTest : public QObject {
    Q_OBJECT

private:
    QTemporaryDir dir_;

    struct Rig {
        std::shared_ptr<FakeTransport> transport = std::make_shared<FakeTransport>();
        std::shared_ptr<MemorySecretStore> store = std::make_shared<MemorySecretStore>();
        FakeBrowser browser;
        SessionManager manager;
        AppSession session{manager};
        QSettings settings;
        SignInController controller;

        explicit Rig(const QString& settingsPath)
            : manager({u"https://halo.test"_s, transport, store, &browser, [] { return kNow; }}),
              settings(settingsPath, QSettings::IniFormat),
              controller(session, transport, browser, settings, 0) {}

        void answerConfig(const QJsonObject& config) {
            transport->queue.push_back(FakeTransport::json(200, config));
            controller.discover();
        }
    };

    QString path(const QString& name) const { return dir_.filePath(name); }

private slots:
    void initTestCase() { QVERIFY(dir_.isValid()); }

    void aLocalServerOffersItsOwnForm() {
        Rig rig(path(u"a.ini"_s));
        QCOMPARE(rig.controller.step(), Step::Discovering);
        rig.answerConfig({{u"mode"_s, u"local"_s}});
        QTRY_COMPARE_WITH_TIMEOUT(rig.controller.step(), Step::Local, 3000);
        QCOMPARE(rig.transport->requests.at(0).url.toString(), u"https://halo.test/auth/config"_s);
    }

    void anOidcServerOffersTheBrowser() {
        Rig rig(path(u"b.ini"_s));
        rig.answerConfig({{u"mode"_s, u"oidc"_s},
                          {u"issuer"_s, u"https://idp.test/"_s},
                          {u"clientId"_s, u"c"_s},
                          {u"scopes"_s, QJsonArray{u"openid"_s}}});
        QTRY_COMPARE_WITH_TIMEOUT(rig.controller.step(), Step::Browser, 3000);
        QCOMPARE(rig.controller.browserLabel(), u"Continue in browser"_s);
    }

    void aModeNobodyKnowsIsSaidSo() {
        Rig rig(path(u"c.ini"_s));
        rig.answerConfig({{u"mode"_s, u"carrier-pigeon"_s}});
        QTRY_COMPARE_WITH_TIMEOUT(rig.controller.step(), Step::Unsupported, 3000);
        QCOMPARE(rig.controller.unsupportedMode(), u"carrier-pigeon"_s);
    }

    void anUnreachableServerKeepsTheTechnicalDetail() {
        Rig rig(path(u"d.ini"_s));
        rig.transport->queue.push_back(FakeTransport::networkFailure());
        rig.controller.discover();
        QTRY_COMPARE_WITH_TIMEOUT(rig.controller.step(), Step::Unreachable, 3000);
        QCOMPARE(rig.controller.detail(), u"offline"_s);
        // Trying again asks again.
        rig.answerConfig({{u"mode"_s, u"local"_s}});
        QTRY_COMPARE_WITH_TIMEOUT(rig.controller.step(), Step::Local, 3000);
        QVERIFY(rig.controller.detail().isEmpty());
    }

    void theFormInsistsOnBothFields() {
        Rig rig(path(u"e.ini"_s));
        rig.answerConfig({{u"mode"_s, u"local"_s}});
        QTRY_COMPARE_WITH_TIMEOUT(rig.controller.step(), Step::Local, 3000);
        rig.controller.submitLocal(u"kenneth"_s, {});
        QCOMPARE(rig.controller.step(), Step::Local);
        QCOMPARE(rig.controller.error(), u"Enter your username and password."_s);
        // Nothing was sent for the empty form.
        QCOMPARE(rig.transport->requests.size(), size_t{1});
    }

    void aWrongPasswordIsToldApartFromAnOfflineServer_data() {
        QTest::addColumn<int>("status");
        QTest::addColumn<QString>("message");
        QTest::newRow("wrong") << 401 << u"The username or password is incorrect."_s;
        QTest::newRow("limited") << 429 << u"Too many attempts. Try again later."_s;
        QTest::newRow("down") << 503 << u"Can't connect to Halo. Try again."_s;
    }

    void aWrongPasswordIsToldApartFromAnOfflineServer() {
        QFETCH(int, status);
        QFETCH(QString, message);
        Rig rig(path(u"f.ini"_s));
        rig.answerConfig({{u"mode"_s, u"local"_s}});
        QTRY_COMPARE_WITH_TIMEOUT(rig.controller.step(), Step::Local, 3000);
        rig.transport->queue.push_back(FakeTransport::text(status, ""));
        rig.controller.submitLocal(u"kenneth"_s, u"pw"_s);
        QCOMPARE(rig.controller.step(), Step::WaitingLocal);
        QTRY_COMPARE_WITH_TIMEOUT(rig.controller.step(), Step::Local, 3000);
        QCOMPARE(rig.controller.error(), message);
        QVERIFY(!rig.session.showApp());
    }

    void aSignInHoldsTheAppBackForItsLastMoment() {
        Rig rig(path(u"g.ini"_s));
        rig.answerConfig({{u"mode"_s, u"local"_s}});
        QTRY_COMPARE_WITH_TIMEOUT(rig.controller.step(), Step::Local, 3000);
        rig.transport->queue.push_back(FakeTransport::json(200, token()));
        rig.transport->queue.push_back(FakeTransport::json(200, me()));
        // The account already has add-ons, so none are installed for it.
        rig.transport->queue.push_back(FakeTransport::json(
            200, {{u"global"_s,
                   QJsonArray{QJsonObject{{u"id"_s, u"a"_s}, {u"manifest"_s, QJsonObject{}}}}},
                  {u"user"_s, QJsonArray()}}));
        QSignalSpy shown(&rig.session, &AppSession::showAppChanged);
        rig.controller.submitLocal(u"kenneth"_s, u"pw"_s);

        QTRY_COMPARE_WITH_TIMEOUT(rig.controller.step(), Step::SignedIn, 3000);
        QCOMPARE(rig.controller.accountName(), u"Kenneth"_s);
        QCOMPARE(rig.controller.accountLabel(), u"HALO ACCOUNT"_s);
        // Signed in, but the page still has its moment.
        QVERIFY(!rig.session.showApp());
        QTRY_VERIFY_WITH_TIMEOUT(rig.session.showApp(),
                                 SignInController::kSignedInDwellMilliseconds + 3000);
        QCOMPARE(rig.session.manager().state(), SessionManager::State::SignedIn);
        // No add-ons were put: only login, me and the list were asked for.
        for (const auto& request : rig.transport->requests) {
            QVERIFY(request.method != "PUT");
        }
    }

    void signingOutStartsThePageOverForTheNextSignIn() {
        Rig rig(path(u"g2.ini"_s));
        const auto signIn = [&rig] {
            rig.transport->queue.push_back(FakeTransport::json(200, token()));
            rig.transport->queue.push_back(FakeTransport::json(200, me()));
            rig.transport->queue.push_back(FakeTransport::json(
                200,
                {{u"global"_s,
                  QJsonArray{QJsonObject{{u"id"_s, u"a"_s}, {u"manifest"_s, QJsonObject{}}}}},
                 {u"user"_s, QJsonArray()}}));
            rig.controller.submitLocal(u"kenneth"_s, u"pw"_s);
            QTRY_VERIFY_WITH_TIMEOUT(rig.session.showApp(),
                                     SignInController::kSignedInDwellMilliseconds + 3000);
        };
        rig.answerConfig({{u"mode"_s, u"local"_s}});
        QTRY_COMPARE_WITH_TIMEOUT(rig.controller.step(), Step::Local, 3000);
        {
            // The typed password goes as soon as the session begins.
            QSignalSpy clearedOnSignIn(&rig.controller, &SignInController::formsCleared);
            signIn();
            QCOMPARE(clearedOnSignIn.count(), 1);
        }
        QCOMPARE(rig.controller.step(), Step::SignedIn);

        QSignalSpy cleared(&rig.controller, &SignInController::formsCleared);
        rig.transport->queue.push_back(FakeTransport::json(200, {{u"mode"_s, u"local"_s}}));
        rig.session.signOut();
        QCOMPARE(cleared.count(), 1);
        QVERIFY(rig.controller.accountName().isEmpty());
        // The server is asked again, and its form comes back.
        QTRY_COMPARE_WITH_TIMEOUT(rig.controller.step(), Step::Local, 3000);
        QVERIFY(!rig.session.showApp());

        signIn();
        QCOMPARE(rig.controller.step(), Step::SignedIn);
    }

    void aFirstSignInInstallsTheDefaultAddons() {
        Rig rig(path(u"h.ini"_s));
        rig.answerConfig({{u"mode"_s, u"local"_s}});
        QTRY_COMPARE_WITH_TIMEOUT(rig.controller.step(), Step::Local, 3000);
        rig.transport->queue.push_back(FakeTransport::json(200, token()));
        rig.transport->queue.push_back(FakeTransport::json(200, me()));
        rig.transport->queue.push_back(
            FakeTransport::json(200, {{u"global"_s, QJsonArray()}, {u"user"_s, QJsonArray()}}));
        rig.transport->queue.push_back(FakeTransport::text(200, "[]"));
        rig.controller.submitLocal(u"kenneth"_s, u"pw"_s);
        QTRY_VERIFY_WITH_TIMEOUT(rig.session.showApp(),
                                 SignInController::kSignedInDwellMilliseconds + 3000);
        const auto put = std::ranges::find(rig.transport->requests, QByteArray("PUT"),
                                           &halo::core::HttpRequest::method);
        QVERIFY(put != rig.transport->requests.end());
        QCOMPARE(put->url.path(), u"/addons"_s);
        const QJsonArray urls = QJsonDocument::fromJson(put->body).array();
        QCOMPARE(urls.size(), 3);
        QVERIFY(urls.at(0).toString().contains(u"cinemeta"_s));
    }

    void aServerOfTheirOwnIsCheckedBeforeThePasswordIsSent() {
        Rig rig(path(u"i.ini"_s));
        rig.answerConfig({{u"mode"_s, u"local"_s}});
        QTRY_COMPARE_WITH_TIMEOUT(rig.controller.step(), Step::Local, 3000);
        rig.controller.openCustom();
        QCOMPARE(rig.controller.step(), SignInController::Step::Custom);
        QCOMPARE(rig.controller.backLabel(), u"Back"_s);

        rig.controller.submitCustom(u"http://not-local.example"_s, u"a"_s, u"b"_s);
        QCOMPARE(rig.controller.step(), Step::Custom);
        QVERIFY(rig.controller.error().contains(u"https"_s));

        // A server that signs in through a web page says so.
        rig.transport->queue.push_back(FakeTransport::json(200, {{u"mode"_s, u"carrier-pigeon"_s}}));
        rig.controller.submitCustom(u"other.example"_s, u"a"_s, u"b"_s);
        QTRY_VERIFY_WITH_TIMEOUT(rig.controller.error().contains(u"web page"_s), 3000);
        QCOMPARE(rig.controller.step(), Step::Custom);
        // A server with single sign-on points to that choice.
        rig.transport->queue.push_back(FakeTransport::json(
            200, {{u"mode"_s, u"oidc"_s},
                  {u"issuer"_s, u"https://idp.test/"_s},
                  {u"clientId"_s, u"c"_s},
                  {u"scopes"_s, QJsonArray{u"openid"_s}}}));
        rig.controller.submitCustom(u"other.example"_s, u"a"_s, u"b"_s);
        QTRY_VERIFY_WITH_TIMEOUT(rig.controller.error().contains(u"single sign-on"_s), 3000);
        // And single sign-on on a password server says that.
        rig.transport->queue.push_back(FakeTransport::json(200, {{u"mode"_s, u"local"_s}}));
        rig.controller.submitCustomSingleSignOn(u"other.example"_s);
        QTRY_VERIFY_WITH_TIMEOUT(rig.controller.error().contains(u"username and password"_s), 3000);
        QCOMPARE(rig.controller.step(), Step::Custom);
        QVERIFY(rig.browser.opened.empty());
        // No password went anywhere.
        for (const auto& request : rig.transport->requests) {
            QVERIFY(!request.body.contains("\"password\""));
        }

        // An unreachable one says that.
        rig.transport->queue.push_back(FakeTransport::networkFailure());
        rig.controller.submitCustom(u"other.example"_s, u"a"_s, u"b"_s);
        QTRY_VERIFY_WITH_TIMEOUT(rig.controller.error().contains(u"reach"_s), 3000);

        rig.controller.closeCustom();
        QCOMPARE(rig.controller.step(), Step::Local);
    }

    void aServerOfTheirOwnIsRememberedForNextTime() {
        Rig rig(path(u"j.ini"_s));
        rig.answerConfig({{u"mode"_s, u"local"_s}});
        QTRY_COMPARE_WITH_TIMEOUT(rig.controller.step(), Step::Local, 3000);
        rig.controller.openCustom();
        rig.transport->queue.push_back(FakeTransport::json(200, {{u"mode"_s, u"local"_s}}));
        rig.transport->queue.push_back(FakeTransport::json(200, token()));
        rig.transport->queue.push_back(FakeTransport::json(200, me()));
        rig.transport->queue.push_back(
            FakeTransport::json(200, {{u"global"_s, QJsonArray()}, {u"user"_s, QJsonArray()}}));
        rig.transport->queue.push_back(FakeTransport::text(200, "[]"));
        rig.controller.submitCustom(u"my.server.example/"_s, u"kenneth"_s, u"pw"_s);
        QTRY_VERIFY_WITH_TIMEOUT(rig.session.showApp(),
                                 SignInController::kSignedInDwellMilliseconds + 3000);
        QCOMPARE(rig.controller.lastServer(), u"https://my.server.example"_s);
        QCOMPARE(rig.session.serverUrl(), u"https://my.server.example"_s);
    }

    void aServerOfTheirOwnWithSingleSignOnSignsInInTheBrowser() {
        Rig rig(path(u"m.ini"_s));
        rig.answerConfig({{u"mode"_s, u"local"_s}});
        QTRY_COMPARE_WITH_TIMEOUT(rig.controller.step(), Step::Local, 3000);
        rig.controller.openCustom();
        rig.browser.script = [](const QUrl& link) -> std::optional<QString> {
            return u"code=the-code&state="_s + QUrlQuery(link).queryItemValue(u"state"_s);
        };
        rig.transport->queue.push_back(FakeTransport::json(
            200, {{u"mode"_s, u"oidc"_s},
                  {u"issuer"_s, u"https://idp.home.example/realm"_s},
                  {u"clientId"_s, u"halo"_s},
                  {u"scopes"_s, QJsonArray{u"openid"_s, u"offline_access"_s}}}));
        rig.transport->queue.push_back(FakeTransport::json(
            200, {{u"authorization_endpoint"_s, u"https://idp.home.example/realm/auth"_s},
                  {u"token_endpoint"_s, u"https://idp.home.example/realm/token"_s}}));
        rig.transport->queue.push_back(FakeTransport::json(
            200, {{u"access_token"_s, u"at"_s}, {u"refresh_token"_s, u"rt"_s}, {u"expires_in"_s, 300}}));
        rig.transport->queue.push_back(FakeTransport::json(200, me()));
        rig.transport->queue.push_back(FakeTransport::json(
            200, {{u"global"_s,
                   QJsonArray{QJsonObject{{u"id"_s, u"lms-files"_s}, {u"manifest"_s, QJsonObject{}}}}},
                  {u"user"_s, QJsonArray()}}));

        rig.controller.submitCustomSingleSignOn(u"media.home.example/halo"_s);
        QTRY_VERIFY_WITH_TIMEOUT(rig.session.showApp(),
                                 SignInController::kSignedInDwellMilliseconds + 5000);
        QCOMPARE(rig.session.manager().kind(), SessionManager::Kind::Oidc);
        QCOMPARE(rig.session.serverUrl(), u"https://media.home.example/halo"_s);
        QCOMPARE(rig.controller.lastServer(), u"https://media.home.example/halo"_s);
        // After the built-in server's own question, the server of their own was
        // asked, then the provider it named, for the Halo client.
        QCOMPARE(rig.browser.opened.size(), size_t{1});
        QCOMPARE(QUrlQuery(rig.browser.opened.front()).queryItemValue(u"client_id"_s), u"halo"_s);
        QCOMPARE(rig.transport->requests.at(2).url.toString(),
                 u"https://idp.home.example/realm/.well-known/openid-configuration"_s);
        // The account is asked for on that server, with the provider's token.
        QCOMPARE(rig.transport->requests.at(4).url.toString(),
                 u"https://media.home.example/halo/auth/me"_s);
    }

    void cancellingASingleSignOnToTheirOwnServerReturnsToItsForm() {
        Rig rig(path(u"n.ini"_s));
        rig.answerConfig({{u"mode"_s, u"local"_s}});
        QTRY_COMPARE_WITH_TIMEOUT(rig.controller.step(), Step::Local, 3000);
        rig.controller.openCustom();
        rig.browser.script = nullptr;
        rig.transport->queue.push_back(FakeTransport::json(
            200, {{u"mode"_s, u"oidc"_s},
                  {u"issuer"_s, u"https://idp.home.example/realm"_s},
                  {u"clientId"_s, u"halo"_s},
                  {u"scopes"_s, QJsonArray{u"openid"_s}}}));
        rig.transport->queue.push_back(FakeTransport::json(
            200, {{u"authorization_endpoint"_s, u"https://idp.home.example/realm/auth"_s},
                  {u"token_endpoint"_s, u"https://idp.home.example/realm/token"_s}}));
        rig.controller.submitCustomSingleSignOn(u"media.home.example"_s);
        QTRY_COMPARE_WITH_TIMEOUT(rig.controller.step(), Step::WaitingBrowser, 3000);
        QTRY_VERIFY_WITH_TIMEOUT(!rig.controller.authUrl().isEmpty(), 3000);
        rig.controller.cancelBrowser();
        QCOMPARE(rig.controller.step(), Step::Custom);
        QVERIFY(rig.controller.error().isEmpty());
        QTest::qWait(100);
        QCOMPARE(rig.controller.step(), Step::Custom);
        // Its way back still leads to the built-in server's own form.
        rig.controller.closeCustom();
        QCOMPARE(rig.controller.step(), Step::Local);
    }

    void aBrowserSignInCanBeCancelled() {
        Rig rig(path(u"k.ini"_s));
        rig.answerConfig({{u"mode"_s, u"oidc"_s},
                          {u"issuer"_s, u"https://idp.test/"_s},
                          {u"clientId"_s, u"c"_s},
                          {u"scopes"_s, QJsonArray{u"openid"_s}}});
        QTRY_COMPARE_WITH_TIMEOUT(rig.controller.step(), Step::Browser, 3000);
        rig.browser.script = nullptr;
        rig.transport->queue.push_back(FakeTransport::json(
            200, {{u"authorization_endpoint"_s, u"https://idp.test/authorize/"_s},
                  {u"token_endpoint"_s, u"https://idp.test/token/"_s}}));
        rig.controller.startBrowser();
        QCOMPARE(rig.controller.step(), Step::WaitingBrowser);
        QTRY_VERIFY_WITH_TIMEOUT(!rig.controller.authUrl().isEmpty(), 3000);
        rig.controller.cancelBrowser();
        QCOMPARE(rig.controller.step(), Step::Browser);
        QVERIFY(rig.controller.error().isEmpty());
        QTest::qWait(100);
        // The late cancellation does not move the page again.
        QCOMPARE(rig.controller.step(), Step::Browser);
    }

    // The browser's answer has signed in; only the account's name is awaited.
    void cancellingOnceTheBrowserSignedInLetsTheAppOpen() {
        Rig rig(path(u"late.ini"_s));
        rig.answerConfig({{u"mode"_s, u"oidc"_s},
                          {u"issuer"_s, u"https://idp.test/"_s},
                          {u"clientId"_s, u"c"_s},
                          {u"scopes"_s, QJsonArray{u"openid"_s}}});
        QTRY_COMPARE_WITH_TIMEOUT(rig.controller.step(), Step::Browser, 3000);
        rig.browser.script = [](const QUrl& link) -> std::optional<QString> {
            return u"code=the-code&state="_s + QUrlQuery(link).queryItemValue(u"state"_s);
        };
        rig.transport->queue.push_back(FakeTransport::json(
            200, {{u"authorization_endpoint"_s, u"https://idp.test/authorize/"_s},
                  {u"token_endpoint"_s, u"https://idp.test/token/"_s}}));
        rig.transport->queue.push_back(FakeTransport::json(
            200, {{u"access_token"_s, u"at"_s}, {u"refresh_token"_s, u"rt"_s}, {u"expires_in"_s, 300}}));
        rig.transport->queue.push_back(FakeTransport::json(200, me()));
        rig.transport->queue.push_back(FakeTransport::json(
            200, {{u"global"_s,
                   QJsonArray{QJsonObject{{u"id"_s, u"lms-files"_s}, {u"manifest"_s, QJsonObject{}}}}},
                  {u"user"_s, QJsonArray()}}));
        bool cancelled = false;
        connect(&rig.session.manager(), &SessionManager::stateChanged, &rig.controller, [&] {
            if (rig.session.manager().state() == SessionManager::State::SignedIn) {
                // Pressed while the page still says to check the browser.
                QTimer::singleShot(0, &rig.controller, [&] {
                    cancelled = rig.controller.step() == Step::WaitingBrowser;
                    rig.controller.cancelBrowser();
                });
            }
        });
        rig.controller.startBrowser();
        QTRY_VERIFY_WITH_TIMEOUT(rig.session.showApp(),
                                 SignInController::kSignedInDwellMilliseconds + 5000);
        QVERIFY(cancelled);
    }

    void aDeclinedBrowserSignInSaysSo() {
        Rig rig(path(u"l.ini"_s));
        rig.answerConfig({{u"mode"_s, u"oidc"_s},
                          {u"issuer"_s, u"https://idp.test/"_s},
                          {u"clientId"_s, u"c"_s},
                          {u"scopes"_s, QJsonArray{u"openid"_s}}});
        QTRY_COMPARE_WITH_TIMEOUT(rig.controller.step(), Step::Browser, 3000);
        rig.browser.script = [](const QUrl&) -> std::optional<QString> {
            return u"error=access_denied"_s;
        };
        rig.transport->queue.push_back(FakeTransport::json(
            200, {{u"authorization_endpoint"_s, u"https://idp.test/authorize/"_s},
                  {u"token_endpoint"_s, u"https://idp.test/token/"_s}}));
        rig.controller.startBrowser();
        QTRY_COMPARE_WITH_TIMEOUT(rig.controller.step(), Step::Declined, 5000);
    }
};

QTEST_GUILESS_MAIN(SignInControllerTest)
#include "tst_sign_in_controller.moc"
