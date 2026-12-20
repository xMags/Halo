#include "auth/SessionManager.h"

#include <QCryptographicHash>
#include <QLoggingCategory>
#include <QTimer>

#include <utility>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

Q_LOGGING_CATEGORY(lcSession, "halo.session")

/// Which server the saved sessions were issued for.
constexpr auto kServerKey = "session.server";

/// Wraps a provider owned elsewhere so a `HaloClient` can share it without
/// owning it. The manager outlives its client.
template <typename T>
std::shared_ptr<TokenProvider> borrowed(T& provider) {
    return std::shared_ptr<TokenProvider>(&provider, [](TokenProvider*) {});
}

/// The download partition of one account on one server: a hash, so the
/// download index names no account. Earlier builds keyed downloads by exactly
/// this, which keeps what they saved reachable.
QString downloadOwnerOf(const QString& serverUrl, const QString& accountId) {
    return QString::fromLatin1(
        QCryptographicHash::hash((serverUrl + u':' + accountId).toUtf8(),
                                 QCryptographicHash::Sha256)
            .toHex());
}

}  // namespace

SessionManager::SessionManager(Options options, QObject* parent)
    : QObject(parent),
      builtInServerUrl_(std::move(options.serverUrl)),
      transport_(std::move(options.transport)),
      store_(std::move(options.store)),
      local_(std::make_shared<LocalAuth>(transport_, store_, options.clock)),
      oidc_(std::make_shared<OidcAuth>(transport_, store_, *options.opener, options.clock)),
      addons_(installedSignInAddons({transport_, store_, options.opener})),
      device_(options.device) {}

SessionManager::~SessionManager() = default;

QString SessionManager::serverUrl() const {
    if (kind_ == Kind::Local && local_->session().has_value()) {
        return local_->session()->serverUrl;
    }
    if (kind_ == Kind::Oidc && oidc_->session().has_value() &&
        !oidc_->session()->serverUrl.isEmpty()) {
        return oidc_->session()->serverUrl;
    }
    return builtInServerUrl_;
}

SignInAddon* SessionManager::addonFor(const QString& mode) const {
    for (const auto& addon : addons_) {
        if (addon->mode() == mode) {
            return addon.get();
        }
    }
    return nullptr;
}

TokenProvider* SessionManager::tokens() const {
    switch (kind_) {
    case Kind::Oidc:
        return oidc_.get();
    case Kind::Local:
        return local_.get();
    case Kind::Addon:
        return addonFor(addonMode_);
    case Kind::None:
        break;
    }
    return nullptr;
}

/// One `restore` across its asynchronous steps.
struct SessionManager::RestoreRun {
    Reply<bool> reply;
};

Backend* SessionManager::backend() noexcept {
    switch (state_) {
    case State::SignedIn:
        return account_.get();
    case State::Device:
        return device_ != nullptr ? device_->backend() : nullptr;
    case State::Starting:
    case State::SignedOut:
        break;
    }
    return nullptr;
}

void SessionManager::restore(Reply<bool> reply) {
    auto run = std::make_shared<RestoreRun>(RestoreRun{std::move(reply)});
    if (device_ == nullptr) {
        readSavedServer(run);
        return;
    }
    // The device's documents are read first: a signed-in start may still
    // have data of Halo without an account to move into the account.
    device_->open([this, run](Result<bool> opened) {
        if (!opened) {
            qCWarning(lcSession) << "the data of Halo without an account could not be read:"
                                 << describe(opened.error());
        }
        readSavedServer(run);
    });
}

void SessionManager::readSavedServer(const std::shared_ptr<RestoreRun>& run) {
    store_->read(
        QString::fromLatin1(kServerKey), [this, run](Result<std::optional<QByteArray>> saved) {
            // Not knowing which server the saved sessions are for is no
            // reason to delete them: none is restored this time, and the next
            // start asks again.
            if (!saved) {
                qCWarning(lcSession) << "the saved server could not be read; no session is "
                                        "restored:"
                                     << describe(saved.error());
                finishRestore(run, false);
                return;
            }
            const bool sameServer =
                saved && saved->has_value() && QString::fromUtf8(**saved) == builtInServerUrl_;
            if (sameServer) {
                tryOidc(run);
                return;
            }
            forgetForeignSessions(run, 0);
        });
}

// A session saved by a build for another server must never reach this one:
// the sessions that do not record their own server are forgotten here, and
// this server is remembered. (A local-account session names its own server,
// so it is kept, and so is a single sign-on session opened on a self-hosted
// server.)
void SessionManager::forgetForeignSessions(const std::shared_ptr<RestoreRun>& run,
                                           std::size_t addonIndex) {
    if (addonIndex == 0) {
        oidc_->restore([this, run](Result<bool> found) {
            const bool ownServer = found && *found && oidc_->session().has_value() &&
                                   !oidc_->session()->serverUrl.isEmpty();
            if (ownServer) {
                forgetForeignSessions(run, 1);
                return;
            }
            oidc_->clear([this, run](Result<std::monostate>) { forgetForeignSessions(run, 1); });
        });
        return;
    }
    if (addonIndex <= addons_.size()) {
        addons_[addonIndex - 1]->clear([this, run, addonIndex](Result<std::monostate>) {
            forgetForeignSessions(run, addonIndex + 1);
        });
        return;
    }
    store_->write(QString::fromLatin1(kServerKey), builtInServerUrl_.toUtf8(),
                  [this, run](Result<std::monostate>) { tryOidc(run); });
}

void SessionManager::tryOidc(const std::shared_ptr<RestoreRun>& run) {
    oidc_->restore([this, run](Result<bool> found) {
        if (found && *found) {
            activate(Kind::Oidc);
            finishRestore(run, true);
            return;
        }
        tryLocal(run);
    });
}

void SessionManager::tryLocal(const std::shared_ptr<RestoreRun>& run) {
    local_->restore([this, run](Result<bool> found) {
        if (found && *found) {
            activate(Kind::Local);
            finishRestore(run, true);
            return;
        }
        tryAddon(run, 0);
    });
}

void SessionManager::tryAddon(const std::shared_ptr<RestoreRun>& run, std::size_t addonIndex) {
    if (addonIndex >= addons_.size()) {
        finishRestore(run, false);
        return;
    }
    SignInAddon& addon = *addons_[addonIndex];
    addon.restore([this, run, addonIndex, &addon](Result<bool> found) {
        if (found && *found) {
            activate(Kind::Addon, addon.mode());
            finishRestore(run, true);
            return;
        }
        tryAddon(run, addonIndex + 1);
    });
}

void SessionManager::finishRestore(const std::shared_ptr<RestoreRun>& run, bool found) {
    if (!found) {
        if (device_ != nullptr && device_->hasProfile()) {
            enterDevice();
            // A first start may have had no network for the built-in add-ons.
            device_->topUpAddons([](Result<std::monostate>) {});
        } else {
            state_ = State::SignedOut;
            emit stateChanged();
        }
    }
    run->reply(found);
}

void SessionManager::enterDevice() {
    kind_ = Kind::None;
    addonMode_.clear();
    accountId_.clear();
    account_.reset();
    client_.reset();
    state_ = State::Device;
    emit stateChanged();
    emit downloadOwnerChanged();
}

void SessionManager::continueWithoutAccount(Reply<std::monostate> reply) {
    if (device_ == nullptr || device_->backend() == nullptr) {
        QTimer::singleShot(0, [reply = std::move(reply)] {
            reply(std::unexpected(
                Error{ErrorKind::Unsupported, u"Halo without an account is not available"_s}));
        });
        return;
    }
    device_->start([this, reply = std::move(reply)](Result<std::monostate> started) {
        if (!started) {
            reply(std::move(started));
            return;
        }
        if (state_ != State::SignedIn) {
            enterDevice();
        }
        reply(std::monostate{});
    });
}

void SessionManager::activate(Kind kind, const QString& addonMode) {
    // Leaving Halo without an account: what plays reports to the device first.
    if (state_ == State::Device) {
        emit ending();
    }
    kind_ = kind;
    addonMode_ = kind == Kind::Addon ? addonMode : QString();
    bindClient();
    state_ = State::SignedIn;
    emit stateChanged();
}

void SessionManager::bindClient() {
    account_.reset();
    client_ = std::make_unique<HaloClient>(HaloClient::Options{
        serverUrl(), transport_, std::shared_ptr<TokenProvider>(tokens(), [](TokenProvider*) {}),
        [this] {
            // Only reached after a refresh failed or was impossible: the
            // session is dead, not merely stale. Deferred, because this
            // runs inside a request that is still being answered.
            QMetaObject::invokeMethod(
                this,
                [this] {
                    if (state_ != State::SignedIn) {
                        return;
                    }
                    endSession();
                    emit sessionEnded();
                },
                Qt::QueuedConnection);
        }});
    AccountBackend::Options account;
    account.client = client_.get();
    account.transport = transport_;
    account_ = std::make_unique<AccountBackend>(std::move(account));
    account_->setTurnedOffAddons(turnedOffAddons_);
}

void SessionManager::setTurnedOffAddons(QSet<QString> ids) {
    turnedOffAddons_ = std::move(ids);
    if (account_ != nullptr) {
        account_->setTurnedOffAddons(turnedOffAddons_);
    }
}

void SessionManager::endSession() {
    if (state_ == State::SignedIn) {
        emit ending();
    }
    const auto forgotten = [](Result<std::monostate> done) {
        if (!done) {
            qCWarning(lcSession) << "could not forget the session:" << describe(done.error());
        }
    };
    switch (kind_) {
    case Kind::Oidc:
        oidc_->clear(forgotten);
        break;
    case Kind::Local:
        local_->signOut(forgotten);
        break;
    case Kind::Addon:
        if (SignInAddon* const addon = addonFor(addonMode_)) {
            addon->clear(forgotten);
        }
        break;
    case Kind::None:
        break;
    }
    kind_ = Kind::None;
    addonMode_.clear();
    accountId_.clear();
    account_.reset();
    client_.reset();
    state_ = State::SignedOut;
    emit stateChanged();
}

void SessionManager::signOut() {
    if (state_ == State::SignedIn || state_ == State::Device) {
        emit ending();
    }
    const auto forgotten = [](Result<std::monostate> done) {
        if (!done) {
            qCWarning(lcSession) << "could not sign out cleanly:" << describe(done.error());
        }
    };
    switch (kind_) {
    case Kind::Oidc:
        oidc_->signOut(forgotten);
        break;
    case Kind::Local:
        local_->signOut(forgotten);
        break;
    case Kind::Addon:
        if (SignInAddon* const addon = addonFor(addonMode_)) {
            addon->signOut(forgotten);
        }
        break;
    case Kind::None:
        break;
    }
    kind_ = Kind::None;
    addonMode_.clear();
    accountId_.clear();
    account_.reset();
    client_.reset();
    state_ = State::SignedOut;
    emit stateChanged();
}

QString SessionManager::downloadOwner() const {
    if (state_ == State::Device) {
        return device_ != nullptr ? device_->downloadOwner() : QString();
    }
    switch (kind_) {
    case Kind::Oidc:
        return oidc_->session().has_value() ? oidc_->session()->downloadOwner : QString();
    case Kind::Local:
        return local_->session().has_value() ? local_->session()->downloadOwner : QString();
    case Kind::Addon:
        if (const SignInAddon* const addon = addonFor(addonMode_)) {
            return addon->downloadOwner();
        }
        break;
    case Kind::None:
        break;
    }
    return {};
}

void SessionManager::setAccountId(const QString& id) {
    if (accountId_ == id) {
        return;
    }
    accountId_ = id;
    emit accountIdChanged();
    if (id.isEmpty() || state_ != State::SignedIn) {
        return;
    }
    // The id the server just vouched for names the downloads, and the session
    // keeps that name for starts that cannot ask.
    setDownloadOwner(downloadOwnerOf(serverUrl(), id));
}

void SessionManager::setDownloadOwner(const QString& downloadOwner) {
    if (downloadOwner == this->downloadOwner()) {
        return;
    }
    switch (kind_) {
    case Kind::Oidc:
        oidc_->setDownloadOwner(downloadOwner);
        break;
    case Kind::Local:
        local_->setDownloadOwner(downloadOwner);
        break;
    case Kind::Addon:
        if (SignInAddon* const addon = addonFor(addonMode_)) {
            addon->setDownloadOwner(downloadOwner);
        }
        break;
    case Kind::None:
        break;
    }
    if (this->downloadOwner() == downloadOwner) {
        emit downloadOwnerChanged();
    }
}

}  // namespace halo::core
