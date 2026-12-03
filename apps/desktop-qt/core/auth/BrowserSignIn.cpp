#include "auth/BrowserSignIn.h"

#include <QUrl>

#include <utility>

namespace halo::core {

namespace {
using Qt::Literals::StringLiterals::operator""_s;
}

std::shared_ptr<BrowserSignIn> BrowserSignIn::start(UrlOpener& opener, quint16 port,
                                                    LinkBuilder link,
                                                    std::function<void(QString)> onOpened,
                                                    SignInReply<Params> done) {
    std::shared_ptr<BrowserSignIn> sign(new BrowserSignIn);
    sign->listener_ = std::make_unique<LoopbackListener>(port);
    if (auto bound = sign->listener_->listen(); !bound) {
        done(std::unexpected(std::move(bound.error())));
        return sign;
    }
    sign->redirectUri_ = sign->listener_->redirectUri();
    const QString url = link(sign->redirectUri_);

    // The wait ends the sign-in, whichever way; the listener is then
    // released from the event loop, not from inside its own callback.
    sign->listener_->wait([sign, done = std::move(done)](SignInResult<Params> params) {
        sign->listener_.release()->deleteLater();
        if (sign->openFailed_) {
            done(std::unexpected(SignInFailure{SignInFailureKind::Unreachable,
                                               u"the browser could not be opened"_s}));
            return;
        }
        done(std::move(params));
    });
    if (!opener.open(QUrl(url))) {
        // Free the port at once instead of leaving it bound until the
        // timeout, and say what happened rather than "cancelled".
        sign->openFailed_ = true;
        sign->listener_->cancel();
        return sign;
    }
    if (onOpened) {
        onOpened(url);
    }
    return sign;
}

void BrowserSignIn::cancel() {
    if (listener_ != nullptr) {
        listener_->cancel();
    }
}

QString BrowserSignIn::redirectUri() const {
    return redirectUri_;
}

}  // namespace halo::core
