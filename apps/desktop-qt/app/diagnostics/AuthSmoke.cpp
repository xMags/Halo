#include "diagnostics/AuthSmoke.h"

#include "auth/AppSession.h"
#include "auth/SignInController.h"

#include <QCoreApplication>
#include <QTextStream>

namespace halo::diagnostics {

using app::AppSession;
using app::SignInController;

namespace {

using Qt::Literals::StringLiterals::operator""_s;

constexpr int kTickMilliseconds = 100;
constexpr int kTimeoutMilliseconds = 15000;

}  // namespace

AuthSmoke::AuthSmoke(QString phase, AppSession& session, SignInController& signIn, QObject* parent)
    : QObject(parent), phase_(std::move(phase)), session_(session), signIn_(signIn) {
    ticker_.setInterval(kTickMilliseconds);
    connect(&ticker_, &QTimer::timeout, this, &AuthSmoke::poll);
    ticker_.start();
}

void AuthSmoke::finish(bool passed, const QString& detail) {
    ticker_.stop();
    QTextStream(stdout) << "SMOKE " << phase_ << (passed ? " passed" : " FAILED") << " " << detail
                        << Qt::endl;
    QCoreApplication::exit(passed ? 0 : 1);
}

void AuthSmoke::poll() {
    elapsed_ += kTickMilliseconds;
    if (elapsed_ > kTimeoutMilliseconds) {
        finish(false, u"timed out"_s);
        return;
    }

    if (phase_ == u"signin"_s) {
        if (!submitted_ && signIn_.step() == SignInController::Step::Local) {
            submitted_ = true;
            signIn_.submitLocal(u"admin"_s, u"fixture-pass"_s);
        }
        if (session_.showApp() && !session_.accountName().isEmpty()) {
            finish(true, u"as %1 (%2)"_s.arg(session_.accountName(), session_.accountLabel()));
        }
        return;
    }
    if (phase_ == u"restore"_s) {
        if (session_.showApp() && !session_.accountName().isEmpty()) {
            finish(true, u"as %1 without signing in"_s.arg(session_.accountName()));
        }
        return;
    }
    if (phase_ == u"signout"_s) {
        if (session_.showApp() && !submitted_) {
            submitted_ = true;
            session_.signOut();
        }
        if (submitted_ && !session_.showApp()) {
            finish(true, u"signed out"_s);
        } else if (!submitted_ && !session_.starting()) {
            finish(true, u"nobody was signed in"_s);
        }
        return;
    }
    if (phase_ == u"none"_s) {
        if (session_.showApp()) {
            finish(false, u"a session was restored"_s);
        } else if (!session_.starting() && elapsed_ > 2000) {
            finish(true, u"no saved session"_s);
        }
        return;
    }
    finish(false, u"unknown phase"_s);
}

}  // namespace halo::diagnostics
