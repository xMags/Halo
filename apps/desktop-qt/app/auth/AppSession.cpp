#include "auth/AppSession.h"

#include "auth/AccountLabel.h"

#include <QLoggingCategory>

#include <algorithm>

namespace halo::app {

namespace {

Q_LOGGING_CATEGORY(lcSession, "halo.session")

/// The first wait before asking for the account again, doubled after each
/// failure up to the longest.
constexpr int kFirstRetryMilliseconds = 5'000;
constexpr int kLongestRetryMilliseconds = 60'000;

/// Whether asking again may get a different answer: no answer at all, or a
/// server that is busy or failing for now. A server that answers with
/// something else (no such endpoint, an answer that cannot be read) will
/// answer the same way the next time.
bool worthAskingAgain(const core::Error& error) {
    switch (error.kind) {
    case core::ErrorKind::Network:
        return true;
    case core::ErrorKind::ServerStatus:
        return error.status == 0 || error.status == 408 || error.status == 429 ||
               error.status >= 500;
    case core::ErrorKind::Unauthorized:
    case core::ErrorKind::InvalidResponse:
    case core::ErrorKind::Cancelled:
    case core::ErrorKind::Storage:
    case core::ErrorKind::Unsupported:
        break;
    }
    return false;
}

}  // namespace

AppSession::AppSession(core::SessionManager& manager, QObject* parent)
    : QObject(parent), manager_(manager) {
    retry_.setSingleShot(true);
    connect(&retry_, &QTimer::timeout, this, &AppSession::loadAccount);
    connect(&manager_, &core::SessionManager::stateChanged, this, [this] {
        if (manager_.state() != core::SessionManager::State::SignedIn) {
            ++generation_;
            retry_.stop();
            failedAttempts_ = 0;
            me_.reset();
            accountName_.clear();
            accountLabel_.clear();
            emit accountChanged();
        }
        emit showAppChanged();
    });
    connect(&manager_, &core::SessionManager::sessionEnded, this, &AppSession::endedByServer);
}

bool AppSession::showApp() const {
    return manager_.state() == core::SessionManager::State::SignedIn && !holding_;
}

bool AppSession::starting() const {
    return manager_.state() == core::SessionManager::State::Starting;
}

void AppSession::setHolding(bool holding) {
    if (holding_ == holding) {
        return;
    }
    holding_ = holding;
    emit showAppChanged();
}

void AppSession::restore() {
    manager_.restore([this](core::Result<bool> found) {
        if (found && *found) {
            loadAccount();
        }
    });
}

void AppSession::signOut() {
    manager_.signOut();
}

void AppSession::loadAccount() {
    retry_.stop();
    core::HaloClient* const client = manager_.client();
    if (client == nullptr) {
        return;
    }
    const quint64 generation = generation_;
    static_cast<void>(client->getMe([this, generation](core::Result<core::Me> me) {
        if (generation != generation_) {
            return;
        }
        if (!me) {
            // Offline, or the server had a bad moment. A refused session ends
            // through the session manager, which stops the asking.
            if (!worthAskingAgain(me.error())) {
                if (me.error().kind != core::ErrorKind::Cancelled) {
                    qCWarning(lcSession)
                        << "the account could not be read:" << core::describe(me.error());
                }
                return;
            }
            const int wait = std::min(kLongestRetryMilliseconds,
                                      kFirstRetryMilliseconds << std::min(failedAttempts_, 4));
            ++failedAttempts_;
            retry_.start(wait);
            return;
        }
        failedAttempts_ = 0;
        me_ = *me;
        manager_.setAccountId(me->id);
        accountName_ = core::accountDisplayName(me->username);
        accountLabel_ = core::accountLabel(&*me);
        emit accountChanged();
    }));
}

}  // namespace halo::app
