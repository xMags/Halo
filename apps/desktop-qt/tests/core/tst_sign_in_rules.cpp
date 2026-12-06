#include "auth/AccountLabel.h"
#include "auth/ServerAddress.h"
#include "auth/SignInFailure.h"

#include <QTest>

using namespace halo::core;
using Qt::Literals::StringLiterals::operator""_s;

// The rules of the retired Tauri client's tests/signIn.test.ts, for the C++ app.
class SignInRulesTest : public QObject {
    Q_OBJECT

private slots:
    void aBuildSignsInToTheHttpsServerItWasGiven() {
        QCOMPARE(parseServerUrl(u"https://halo.example.com/"_s).value(),
                 u"https://halo.example.com"_s);
        QCOMPARE(parseServerUrl(u"  https://halo.example.com/api/ "_s).value(),
                 u"https://halo.example.com/api"_s);
        QCOMPARE(parseServerUrl(u"https://Halo.Example.com:443"_s).value(),
                 u"https://halo.example.com"_s);
        QCOMPARE(parseServerUrl(u"https://halo.example.com:8443"_s).value(),
                 u"https://halo.example.com:8443"_s);
    }

    void plainHttpIsAcceptedOnlyForThisMachine() {
        QCOMPARE(parseServerUrl(u"http://127.0.0.1:18790"_s).value(), u"http://127.0.0.1:18790"_s);
        QCOMPARE(parseServerUrl(u"http://localhost:18790"_s).value(), u"http://localhost:18790"_s);
        QCOMPARE(parseServerUrl(u"http://[::1]:18790"_s).value(), u"http://[::1]:18790"_s);
        QCOMPARE(parseServerUrl(u"http://halo.example.com"_s).error(), AddressProblem::NotHttps);
        QCOMPARE(parseServerUrl(u"ftp://halo.example.com"_s).error(), AddressProblem::NotHttps);
    }

    void aBuildWithoutAUsableAddressIsRefused() {
        QCOMPARE(parseServerUrl({}).error(), AddressProblem::Empty);
        QCOMPARE(parseServerUrl(u"   "_s).error(), AddressProblem::Empty);
        QCOMPARE(parseServerUrl(u"halo.example.com"_s).error(), AddressProblem::NotAddress);
        QCOMPARE(parseServerUrl(u"https://user:pw@halo.example.com"_s).error(),
                 AddressProblem::ExtraParts);
        QCOMPARE(parseServerUrl(u"https://halo.example.com/?x=1"_s).error(),
                 AddressProblem::ExtraParts);
        QCOMPARE(parseServerUrl(u"https://halo.example.com/#top"_s).error(),
                 AddressProblem::ExtraParts);
    }

    void aTypedAddressGetsHttpsAndKeepsItsPath() {
        QCOMPARE(parseServerAddress(u" halo.example.com/ "_s).value(),
                 u"https://halo.example.com"_s);
        QCOMPARE(parseServerAddress(u"https://halo.example.com/api/"_s).value(),
                 u"https://halo.example.com/api"_s);
        QCOMPARE(parseServerAddress(u"http://localhost:8787"_s).value(),
                 u"http://localhost:8787"_s);
        // A bare host, even a local one with a port, gets https in front.
        QCOMPARE(parseServerAddress(u"localhost:8787"_s).value(), u"https://localhost:8787"_s);
        QCOMPARE(parseServerAddress({}).error(), AddressProblem::Empty);
        QCOMPARE(parseServerAddress(u"http://halo.example.com"_s).error(),
                 AddressProblem::NotHttps);
        QCOMPARE(parseServerAddress(u"https://user:pw@halo.example.com"_s).error(),
                 AddressProblem::ExtraParts);
        QCOMPARE(parseServerAddress(u"https://halo.example.com/?x=1"_s).error(),
                 AddressProblem::ExtraParts);
        QCOMPARE(parseServerAddress(u"https://"_s).error(), AddressProblem::NotAddress);
    }

    void theListenersCancelAndTimeoutBecomeCancelledAndExpired() {
        QCOMPARE(loopbackWaitFailure(u"sign-in cancelled"_s).kind, SignInFailureKind::Cancelled);
        QCOMPARE(loopbackWaitFailure(u"sign-in timed out waiting for the browser redirect"_s).kind,
                 SignInFailureKind::Expired);
    }

    void aListenerThatCouldNotStartKeepsItsMessage() {
        const SignInFailure failure = loopbackWaitFailure(
            u"cannot bind 127.0.0.1:17871: in use (is another sign-in pending?)"_s);
        QCOMPARE(failure.kind, SignInFailureKind::Unreachable);
        QCOMPARE(failure.message,
                 u"cannot bind 127.0.0.1:17871: in use (is another sign-in pending?)"_s);
    }

    void onlyAccessDeniedInTheCallbackCountsAsDeclined() {
        const auto declined =
            callbackFailure({{u"error"_s, u"access_denied"_s}, {u"state"_s, u"s"_s}});
        QVERIFY(declined.has_value());
        QCOMPARE(declined->kind, SignInFailureKind::Declined);
        QVERIFY(!callbackFailure({{u"error"_s, u"server_error"_s}}).has_value());
        QVERIFY(!callbackFailure({{u"code"_s, u"c"_s}, {u"state"_s, u"s"_s}}).has_value());
    }

    void aCodeRedeemedTooLateIsAnExpiredRequest() {
        QCOMPARE(tokenEndpointFailure(u"invalid_grant"_s, u"Code is expired"_s).kind,
                 SignInFailureKind::Expired);
    }

    void aProvidersRefusalKeepsItsReason() {
        const SignInFailure failure = tokenEndpointFailure(u"invalid_client"_s, {});
        QCOMPARE(failure.kind, SignInFailureKind::Refused);
        QCOMPARE(failure.message, u"invalid_client"_s);
        QCOMPARE(tokenEndpointFailure(u"access_denied"_s, u"This account is disabled."_s).message,
                 u"This account is disabled."_s);
    }

    void theAccountCaptionNamesTierOrRole() {
        Me me;
        me.isAdmin = true;
        me.plan = u"premium"_s;
        QCOMPARE(accountLabel(&me), u"PREMIUM"_s);
        me.plan = u"free"_s;
        me.isAdmin = false;
        QCOMPARE(accountLabel(&me), u"FREE"_s);
        me.plan.reset();
        QCOMPARE(accountLabel(&me), u"HALO ACCOUNT"_s);
        me.isAdmin = true;
        QCOMPARE(accountLabel(&me), u"ADMIN \u00B7 HALO ACCOUNT"_s);
        QCOMPARE(accountLabel(nullptr), u"HALO ACCOUNT"_s);
        QCOMPARE(accountDisplayName(u"kenneth"_s), u"Kenneth"_s);
        QCOMPARE(accountDisplayName({}), QString());
    }

    void theLocalFormNamesWhatWentWrong() {
        QCOMPARE(localSignInProblem(401), LocalSignInProblem::BadCredentials);
        QCOMPARE(localSignInProblem(429), LocalSignInProblem::TooManyAttempts);
        QCOMPARE(localSignInProblem(0), LocalSignInProblem::CannotConnect);
        QCOMPARE(localSignInProblem(500), LocalSignInProblem::CannotConnect);
    }
};

QTEST_APPLESS_MAIN(SignInRulesTest)
#include "tst_sign_in_rules.moc"
