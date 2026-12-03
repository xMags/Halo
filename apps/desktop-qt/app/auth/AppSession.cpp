#include "auth/AppSession.h"

#include "auth/AccountLabel.h"

namespace halo::app {

AppSession::AppSession(core::SessionManager& manager, QObject* parent)
    : QObject(parent), manager_(manager) {
    connect(&manager_, &core::SessionManager::stateChanged, this, [this] {
        if (manager_.state() != core::SessionManager::State::SignedIn) {
            ++generation_;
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
    core::HaloClient* const client = manager_.client();
    if (client == nullptr) {
        return;
    }
    const quint64 generation = generation_;
    static_cast<void>(client->getMe([this, generation](core::Result<core::Me> me) {
        if (generation != generation_ || !me) {
            return;
        }
        me_ = *me;
        manager_.setAccountId(me->id);
        accountName_ = core::accountDisplayName(me->username);
        accountLabel_ = core::accountLabel(&*me);
        emit accountChanged();
    }));
}

}  // namespace halo::app
