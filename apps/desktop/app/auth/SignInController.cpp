#include "auth/SignInController.h"

#include "auth/AccountLabel.h"
#include "auth/AppSession.h"
#include "auth/DefaultAddons.h"
#include "auth/ServerAddress.h"
#include "auth/SignInFailure.h"

#include <QDesktopServices>
#include <QTimer>
#include <QUrl>

#include <utility>

namespace halo::app {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

constexpr auto kLastServerKey = "signin/lastServer";

QString addressMessage(core::AddressProblem problem) {
    switch (problem) {
    case core::AddressProblem::Empty:
        return QObject::tr("Enter your server’s address.");
    case core::AddressProblem::NotAddress:
        return QObject::tr("That isn’t a server address.");
    case core::AddressProblem::NotHttps:
        return QObject::tr("Use an https address. Plain http only works for a server on this PC.");
    case core::AddressProblem::ExtraParts:
        break;
    }
    return QObject::tr("Enter only the server’s address.");
}

QString localMessage(int status) {
    switch (core::localSignInProblem(status)) {
    case core::LocalSignInProblem::BadCredentials:
        return QObject::tr("The username or password is incorrect.");
    case core::LocalSignInProblem::TooManyAttempts:
        return QObject::tr("Too many attempts. Try again later.");
    case core::LocalSignInProblem::CannotConnect:
        break;
    }
    return QObject::tr("Can't connect to Halo. Try again.");
}

}  // namespace

SignInController::SignInController(AppSession& session,
                                   std::shared_ptr<core::HttpTransport> transport,
                                   core::UrlOpener& opener, QSettings& settings,
                                   quint16 callbackPort, QObject* parent)
    : QObject(parent),
      session_(session),
      transport_(std::move(transport)),
      opener_(opener),
      settings_(settings),
      callbackPort_(callbackPort) {
    connect(&session_.manager(), &core::SessionManager::stateChanged, this,
            &SignInController::sessionChanged);
}

SignInController::~SignInController() = default;

QString SignInController::lastServer() const {
    return settings_.value(QString::fromLatin1(kLastServerKey)).toString();
}

QString SignInController::builtInServer() const {
    return session_.manager().builtInServerUrl();
}

core::SignInAddon* SignInController::addon() const {
    return method_.kind == Method::Kind::Addon ? session_.manager().addonFor(method_.addonMode)
                                               : nullptr;
}

QString SignInController::browserLabel() const {
    if (const core::SignInAddon* const found = addon()) {
        return found->buttonLabel();
    }
    return tr("Continue in browser");
}

QString SignInController::backLabel() const {
    if (customBack_.step != Step::Browser) {
        return tr("Back");
    }
    // "Continue with Magneto" becomes "Sign in with Magneto instead".
    QString label = browserLabel();
    if (label.startsWith(u"Continue"_s)) {
        label = u"Sign in"_s + label.mid(8);
    }
    return tr("%1 instead").arg(label);
}

void SignInController::setStep(Step step, const QString& error) {
    step_ = step;
    error_ = error;
    emit stepChanged();
}

void SignInController::restAt(const Resting& resting) {
    detail_ = resting.detail;
    unsupportedMode_ = resting.unsupportedMode;
    setStep(resting.step, resting.error);
}

SignInController::Resting SignInController::settled(const Resting& resting) const {
    if (resting.step == Step::Discovering && discovered_.has_value()) {
        return *discovered_;
    }
    return resting;
}

void SignInController::discover() {
    const quint64 id = ++discovery_;
    discovered_.reset();
    detail_.clear();
    setStep(Step::Discovering);
    anonymous_ = std::make_unique<core::HaloClient>(
        core::HaloClient::Options{builtInServer(), transport_, nullptr, nullptr});
    static_cast<void>(anonymous_->getAuthConfig([this, id](core::Result<core::AuthConfig> config) {
        if (id != discovery_) {
            return;
        }
        Resting found;
        method_ = {};
        if (!config) {
            found = {Step::Unreachable, {}, config.error().message, {}};
        } else if (config->mode == u"local"_s) {
            found.step = Step::Local;
        } else if (config->mode == u"oidc"_s) {
            method_ = {Method::Kind::Oidc, *config, {}};
            found.step = Step::Browser;
        } else if (session_.manager().addonFor(config->mode) != nullptr) {
            method_ = {Method::Kind::Addon, *config, config->mode};
            found.step = Step::Browser;
        } else {
            // Neither built-in mode, and this build carries no add-on for it.
            found = {Step::Unsupported, {}, {}, config->mode};
        }
        discovered_ = found;
        if (step_ == Step::Discovering) {
            restAt(found);
        } else if (step_ == Step::Custom && customBack_.step == Step::Discovering) {
            // The form opened while asking goes back to the answer, not a spinner.
            customBack_ = found;
            emit stepChanged();
        }
    }));
}

// A session that ends (signed out here, or ended by the server) brings the
// page back. It must not stay on "You're all set" for an account that is
// gone, nor keep the last person's password in its fields; and the server
// is asked again, since it may sign in differently by now.
void SignInController::sessionChanged() {
    // Halo without an account counts as in use too: its sign-in page opens
    // over the app and keeps its place.
    const core::SessionManager::State state = session_.manager().state();
    const bool signedIn = state == core::SessionManager::State::SignedIn ||
                          state == core::SessionManager::State::Device;
    const bool ended = signedIn_ && !signedIn;
    const bool began = !signedIn_ && signedIn;
    signedIn_ = signedIn;
    // The page stays alive behind the app: what was typed into it is not
    // kept for the whole session.
    if (began) {
        emit formsCleared();
    }
    if (!ended) {
        return;
    }
    ++attempt_;
    if (call_ != nullptr) {
        call_->cancel();
        call_.reset();
    }
    session_.setHolding(false);
    accountName_.clear();
    accountLabel_.clear();
    authUrl_.clear();
    emit authUrlChanged();
    emit formsCleared();
    discover();
}

void SignInController::openCustom() {
    switch (step_) {
    case Step::Discovering:
    case Step::Unreachable:
    case Step::Unsupported:
    case Step::Local:
    case Step::Browser:
        customBack_ = {step_, error_, detail_, unsupportedMode_};
        detail_.clear();
        setStep(Step::Custom);
        break;
    default:
        break;
    }
}

void SignInController::closeCustom() {
    if (step_ == Step::Custom) {
        restAt(settled(customBack_));
    }
}

void SignInController::submitLocal(const QString& username, const QString& password) {
    if (username.isEmpty() || password.isEmpty()) {
        setStep(Step::Local, tr("Enter your username and password."));
        return;
    }
    const quint64 id = ++attempt_;
    setStep(Step::WaitingLocal);
    session_.manager().local().signIn(
        builtInServer(), username, password, [this, id](core::Result<std::monostate> done) {
            if (id != attempt_) {
                return;
            }
            if (!done) {
                setStep(Step::Local, localMessage(done.error().status));
                return;
            }
            finish(id, core::SessionManager::Kind::Local, {});
        });
}

void SignInController::submitCustom(const QString& server, const QString& username,
                                    const QString& password) {
    const auto fail = [this](const QString& message) {
        customBack_ = settled(customBack_);
        setStep(Step::Custom, message);
    };
    const auto address = core::parseServerAddress(server);
    if (!address) {
        fail(addressMessage(address.error()));
        return;
    }
    if (username.isEmpty() || password.isEmpty()) {
        fail(tr("Enter your username and password."));
        return;
    }
    const quint64 id = ++attempt_;
    setStep(Step::WaitingLocal);
    anonymous_ = std::make_unique<core::HaloClient>(
        core::HaloClient::Options{*address, transport_, nullptr, nullptr});
    static_cast<void>(anonymous_->getAuthConfig([this, id, address = *address, username, password,
                                                 fail](core::Result<core::AuthConfig> config) {
        if (id != attempt_) {
            return;
        }
        if (!config) {
            fail(tr("Couldn’t reach that server. Check the address and try again."));
            return;
        }
        if (config->mode == u"oidc"_s) {
            fail(tr("That server uses single sign-on. Choose Single sign-on instead."));
            return;
        }
        if (config->mode != u"local"_s) {
            fail(tr("That server signs in through a web page, not a username and password."));
            return;
        }
        session_.manager().local().signIn(
            address, username, password,
            [this, id, address, fail](core::Result<std::monostate> done) {
                if (id != attempt_) {
                    return;
                }
                if (!done) {
                    fail(localMessage(done.error().status));
                    return;
                }
                settings_.setValue(QString::fromLatin1(kLastServerKey), address);
                finish(id, core::SessionManager::Kind::Local, {});
            });
    }));
}

void SignInController::submitCustomSingleSignOn(const QString& server) {
    const auto fail = [this](const QString& message) {
        customBack_ = settled(customBack_);
        setStep(Step::Custom, message);
    };
    const auto address = core::parseServerAddress(server);
    if (!address) {
        fail(addressMessage(address.error()));
        return;
    }
    const quint64 id = ++attempt_;
    setStep(Step::WaitingLocal);
    anonymous_ = std::make_unique<core::HaloClient>(
        core::HaloClient::Options{*address, transport_, nullptr, nullptr});
    static_cast<void>(anonymous_->getAuthConfig(
        [this, id, address = *address, fail](core::Result<core::AuthConfig> config) {
            if (id != attempt_) {
                return;
            }
            if (!config) {
                fail(tr("Couldn’t reach that server. Check the address and try again."));
                return;
            }
            if (config->mode == u"local"_s) {
                fail(tr("That server signs in with a username and password."));
                return;
            }
            if (config->mode != u"oidc"_s) {
                fail(tr("That server signs in a way this version of Halo can’t use."));
                return;
            }
            startCustomBrowser(id, address, *config);
        }));
}

void SignInController::startCustomBrowser(quint64 attempt, const QString& server,
                                          const core::AuthConfig& config) {
    customBrowser_ = true;
    authUrl_.clear();
    emit authUrlChanged();
    setStep(Step::WaitingBrowser);
    const auto opened = [this, attempt](QString link) {
        if (attempt != attempt_) {
            return;
        }
        authUrl_ = std::move(link);
        emit authUrlChanged();
    };
    const auto done = [this, attempt, server](core::SignInResult<std::monostate> result) {
        if (attempt != attempt_) {
            return;
        }
        customBrowser_ = false;
        if (!result) {
            customBack_ = settled(customBack_);
            setStep(Step::Custom, customBrowserMessage(result.error()));
            return;
        }
        settings_.setValue(QString::fromLatin1(kLastServerKey), server);
        finish(attempt, core::SessionManager::Kind::Oidc, {});
    };
    call_ = session_.manager().oidc().signIn(config, callbackPort_, opened, done, server);
}

QString SignInController::customBrowserMessage(const core::SignInFailure& failure) {
    switch (failure.kind) {
    case core::SignInFailureKind::Cancelled:
        return {};
    case core::SignInFailureKind::Refused:
        return failure.message;
    case core::SignInFailureKind::Declined:
        return tr("The sign-in was declined.");
    case core::SignInFailureKind::Expired:
        return tr("The sign-in took too long. Try again.");
    case core::SignInFailureKind::Unreachable:
        break;
    }
    return tr("Couldn’t sign in with that server. Try again.");
}

void SignInController::startBrowser() {
    if (method_.kind == Method::Kind::None) {
        return;
    }
    customBrowser_ = false;
    const quint64 id = ++attempt_;
    authUrl_.clear();
    emit authUrlChanged();
    setStep(Step::WaitingBrowser);
    const auto opened = [this, id](QString link) {
        if (id != attempt_) {
            return;
        }
        authUrl_ = std::move(link);
        emit authUrlChanged();
    };
    const auto done = [this, id](core::SignInResult<std::monostate> result) {
        if (id != attempt_) {
            return;
        }
        if (!result) {
            failedBrowser(result.error());
            return;
        }
        finish(id,
               method_.kind == Method::Kind::Oidc ? core::SessionManager::Kind::Oidc
                                                  : core::SessionManager::Kind::Addon,
               method_.addonMode);
    };
    if (method_.kind == Method::Kind::Oidc) {
        call_ = session_.manager().oidc().signIn(method_.config, callbackPort_, opened, done);
    } else if (core::SignInAddon* const found = addon()) {
        call_ = found->signIn(builtInServer(), method_.config, callbackPort_, opened, done);
    }
}

void SignInController::failedBrowser(const core::SignInFailure& failure) {
    switch (failure.kind) {
    case core::SignInFailureKind::Cancelled:
        setStep(Step::Browser);
        return;
    case core::SignInFailureKind::Refused:
        setStep(Step::Browser, failure.message);
        return;
    case core::SignInFailureKind::Declined:
        setStep(Step::Declined);
        return;
    case core::SignInFailureKind::Expired:
        setStep(Step::Expired);
        return;
    case core::SignInFailureKind::Unreachable:
        break;
    }
    detail_ = failure.message;
    setStep(Step::Unreachable);
}

void SignInController::cancelBrowser() {
    // Too late: the browser's answer signed in, and the page only waits for
    // the account's name. Going back would leave it over a signed-in app.
    if (session_.manager().state() == core::SessionManager::State::SignedIn) {
        return;
    }
    ++attempt_;
    if (call_ != nullptr) {
        call_->cancel();
        call_.reset();
    }
    // A sign-in to a server of the person's own goes back to its form.
    if (std::exchange(customBrowser_, false)) {
        customBack_ = settled(customBack_);
        setStep(Step::Custom);
        return;
    }
    setStep(Step::Browser);
}

void SignInController::openAuthUrl() {
    if (!authUrl_.isEmpty()) {
        static_cast<void>(opener_.open(QUrl(authUrl_)));
    }
}

void SignInController::openHelp() {
    static_cast<void>(opener_.open(QUrl(kHelpUrl)));
}

// Binds the new session, shows "You're all set" while the account gets ready
// (a first sign-in installs the default add-ons, which must exist before the
// home page draws), then lets the app in.
void SignInController::finish(quint64 attempt, core::SessionManager::Kind kind,
                              const QString& addonMode) {
    session_.setHolding(true);
    session_.manager().activate(kind, addonMode);
    core::HaloClient* const client = session_.manager().client();

    const auto ready = std::make_shared<int>(2);
    const auto openApp = [this, attempt, ready] {
        if (--*ready > 0 || attempt != attempt_) {
            return;
        }
        session_.setHolding(false);
        session_.loadAccount();
    };
    QTimer::singleShot(kSignedInDwellMilliseconds, this, openApp);

    static_cast<void>(client->getMe([this, attempt, openApp](core::Result<core::Me> me) {
        if (attempt != attempt_) {
            return;
        }
        accountName_ = me ? core::accountDisplayName(me->username) : QString();
        accountLabel_ = core::accountLabel(me ? &*me : nullptr);
        setStep(Step::SignedIn);
        // A first sign-in seeds the default add-ons. Best effort: the first
        // sign-in must still succeed if a default is down.
        // The client is asked for again: the session may have ended meanwhile.
        core::HaloClient* const current = session_.manager().client();
        if (current == nullptr) {
            return;
        }
        static_cast<void>(
            current->getAddons([this, openApp](core::Result<core::AddonsResponse> addons) {
                core::HaloClient* const client = session_.manager().client();
                if (client == nullptr) {
                    return;
                }
                if (!addons || !addons->global.isEmpty() || !addons->user.isEmpty()) {
                    openApp();
                    return;
                }
                static_cast<void>(client->putAddons(
                    core::defaultAddonUrls(),
                    [openApp](core::Result<QList<core::AddonEntry>>) { openApp(); }));
            }));
    }));
}

}  // namespace halo::app
