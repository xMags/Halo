#pragma once

#include "api/TokenProvider.h"
#include "api/Types.h"
#include "async/Reply.h"
#include "auth/SignInFailure.h"
#include "auth/UrlOpener.h"
#include "net/HttpTransport.h"
#include "secrets/SecretStore.h"

#include <QString>

#include <functional>
#include <memory>
#include <variant>
#include <vector>

namespace halo::core {

/// A sign-in method a local build adds for a server auth mode this app does
/// not know itself (it knows OIDC and local accounts). Public builds install
/// none. A local build puts its sources in `local/desktop-qt/`, a
/// git-ignored folder at the repository root, with an `addons.cmake` that
/// names them; CMake compiles them into `halo_core` when the folder is
/// there (see `core/CMakeLists.txt`).
///
/// An add-on owns its whole session: persistence, the token the API client
/// sends, what a 401 means, and sign-out. It keeps the app's rule that only
/// a definitive rejection ends a session and a network failure never does.
class SignInAddon : public TokenProvider {
public:
    /// The `/auth/config` mode this add-on signs in for.
    [[nodiscard]] virtual QString mode() const = 0;

    /// The sign-in button's text.
    [[nodiscard]] virtual QString buttonLabel() const = 0;

    /// Runs the browser sign-in for the server at `serverUrl`, whose
    /// `/auth/config` answered `config`, and keeps the session it gets.
    /// `callbackPort` is the loopback port to listen on (0 for any free
    /// one, in tests). `onOpened` hears the sign-in link once the browser
    /// has it. The returned call cancels the wait. A refusal by the
    /// provider is `SignInFailureKind::Refused` with its reason.
    virtual Call signIn(const QString& serverUrl, const AuthConfig& config, quint16 callbackPort,
                        std::function<void(QString)> onOpened,
                        SignInReply<std::monostate> reply) = 0;

    /// Loads the saved session; answers whether there was one.
    virtual void restore(Reply<bool> reply) = 0;

    /// Forgets the session on this device only.
    virtual void clear(Reply<std::monostate> reply) = 0;

    /// Ends the session with the provider (best effort) and forgets it.
    virtual void signOut(Reply<std::monostate> reply) = 0;

    /// The opaque partition for the downloads of the session; empty while
    /// there is none yet.
    [[nodiscard]] virtual QString downloadOwner() const = 0;
    virtual void setDownloadOwner(const QString& downloadOwner) = 0;
};

/// What an add-on needs from the app.
struct SignInAddonDependencies {
    std::shared_ptr<HttpTransport> transport;
    std::shared_ptr<SecretStore> store;
    /// Outlives the add-ons.
    UrlOpener* opener = nullptr;
};

/// The add-ons this build carries: none in a public build.
[[nodiscard]] std::vector<std::unique_ptr<SignInAddon>> installedSignInAddons(
    const SignInAddonDependencies& dependencies);

}  // namespace halo::core
