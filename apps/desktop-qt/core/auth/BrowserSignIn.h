#pragma once

#include "async/Reply.h"
#include "auth/LoopbackListener.h"
#include "auth/SignInFailure.h"
#include "auth/UrlOpener.h"

#include <QString>

#include <functional>
#include <memory>

namespace halo::core {

/// The browser half of any sign-in that ends in a redirect to this PC
/// (OIDC and the sign-in add-ons): bind the loopback listener, open the
/// sign-in page in the default browser, and hand back the redirect's query
/// parameters. The listener is bound before the browser opens, so the
/// redirect can never race the bind.
class BrowserSignIn final : public HttpCall {
public:
    using Params = LoopbackListener::Params;
    /// Builds the sign-in link from the redirect URI the listener ended up with.
    using LinkBuilder = std::function<QString(const QString& redirectUri)>;

    /// Starts at once. `done` runs once: with the redirect's parameters, or
    /// why there are none (the person backed out, the provider declined, the
    /// wait timed out, the port was taken, the browser would not open).
    /// `onOpened` hears the link once the browser has it, so the page can
    /// offer to open it again. The returned call cancels the wait.
    [[nodiscard]] static std::shared_ptr<BrowserSignIn> start(UrlOpener& opener, quint16 port,
                                                              LinkBuilder link,
                                                              std::function<void(QString)> onOpened,
                                                              SignInReply<Params> done);

    void cancel() override;

    /// The redirect URI the provider was told. Valid once started.
    [[nodiscard]] QString redirectUri() const;

private:
    BrowserSignIn() = default;

    std::unique_ptr<LoopbackListener> listener_;
    QString redirectUri_;
    bool openFailed_ = false;
};

}  // namespace halo::core
