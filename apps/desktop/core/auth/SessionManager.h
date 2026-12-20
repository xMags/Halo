#pragma once

#include "api/AccountBackend.h"
#include "api/HaloClient.h"
#include "async/Reply.h"
#include "auth/LocalAuth.h"
#include "auth/OidcAuth.h"
#include "auth/SignInAddon.h"
#include "auth/UrlOpener.h"
#include "device/DeviceMode.h"
#include "net/HttpTransport.h"
#include "secrets/SecretStore.h"

#include <QObject>
#include <QSet>
#include <QString>

#include <memory>
#include <optional>
#include <variant>
#include <vector>

namespace halo::core {

/// Who the app is signed in as, and the client that speaks for them.
///
/// The server a build signs in to is fixed when it is built. A session saved
/// for another server (the same machine ran a build for a different one)
/// must never reach this one: it is wiped locally only, since signing out of
/// the other server is not this build's call. A local-account session is the
/// exception: it records the server it was opened on and only ever talks to
/// that one, so it is kept, and it may name a server of the person's own.
///
/// Only a definitive rejection ends a session (the provider refused the
/// refresh, or there is no way to refresh); a network failure never does.
/// That policy lives in the auth modules and the client; this class reacts.
/// GUI thread only.
class SessionManager final : public QObject {
    Q_OBJECT

public:
    enum class State {
        /// `restore` has not finished.
        Starting,
        SignedOut,
        SignedIn,
        /// Halo used without an account: the device backend answers.
        Device,
    };

    /// Which kind of sign-in the session runs under.
    enum class Kind { None, Oidc, Local, Addon };

    struct Options {
        /// The server this build signs in to, as `parseServerUrl` gives it.
        QString serverUrl;
        std::shared_ptr<HttpTransport> transport;
        std::shared_ptr<SecretStore> store;
        /// Outlives the manager.
        UrlOpener* opener = nullptr;
        LocalAuth::Clock clock;
        /// Halo without an account; outlives the manager. Null leaves the
        /// mode out.
        device::DeviceMode* device = nullptr;
    };

    explicit SessionManager(Options options, QObject* parent = nullptr);
    ~SessionManager() override;

    [[nodiscard]] State state() const noexcept { return state_; }
    [[nodiscard]] Kind kind() const noexcept { return kind_; }
    /// The add-on's mode while `kind` is `Addon`; empty otherwise.
    [[nodiscard]] const QString& addonMode() const noexcept { return addonMode_; }

    /// The server the app is talking to: the built-in one, or the
    /// self-hosted server a local-account or single sign-on session was
    /// opened on.
    [[nodiscard]] QString serverUrl() const;
    [[nodiscard]] const QString& builtInServerUrl() const noexcept { return builtInServerUrl_; }

    /// The signed-in account's client; null while signed out.
    [[nodiscard]] HaloClient* client() noexcept { return client_.get(); }
    /// What answers the app's pages: the account's client, or the device
    /// backend without an account; null while neither is in use.
    [[nodiscard]] Backend* backend() noexcept;

    /// The add-ons the viewer turned off, from their synced settings: the
    /// account's backend stops asking their own among them. Kept across a new
    /// sign-in until the settings say otherwise. Without an account the
    /// device's backend reads the same setting itself.
    void setTurnedOffAddons(QSet<QString> ids);
    /// Halo without an account, when this build has it.
    [[nodiscard]] device::DeviceMode* device() noexcept { return device_; }

    // The sign-in methods, for the sign-in page to drive. After one of them
    // succeeds, `activate` binds the client to it.
    [[nodiscard]] LocalAuth& local() noexcept { return *local_; }
    [[nodiscard]] OidcAuth& oidc() noexcept { return *oidc_; }
    [[nodiscard]] SignInAddon* addonFor(const QString& mode) const;
    [[nodiscard]] const std::vector<std::unique_ptr<SignInAddon>>& addons() const noexcept {
        return addons_;
    }

    /// Looks for a saved session of any kind and binds the client to it.
    /// Answers whether one was found. Without one, Halo continues without an
    /// account when it was last used that way here (the state is `Device`).
    void restore(Reply<bool> reply);

    /// Starts (or resumes) Halo without an account; answers once the
    /// built-in add-ons are in.
    void continueWithoutAccount(Reply<std::monostate> reply);

    /// Called after a sign-in succeeded (its session is already saved).
    void activate(Kind kind, const QString& addonMode = {});

    /// Signs out: ends the session with its provider where there is one,
    /// forgets it on this device, and drops the client.
    void signOut();

    /// The transport the session's requests use, for requests of the app's
    /// own (a video's hash is read from the file's host with it).
    [[nodiscard]] std::shared_ptr<HttpTransport> transport() const { return transport_; }

    /// The signed-in person's id on the server, once the server has said it
    /// this run; empty before. Setting it also names the session's downloads
    /// (see `downloadOwner`).
    [[nodiscard]] const QString& accountId() const noexcept { return accountId_; }
    void setAccountId(const QString& id);

    /// The opaque partition of this session's downloads, saved with the
    /// session so a start without the network still finds them; empty until
    /// the account's id has been known once.
    [[nodiscard]] QString downloadOwner() const;
    void setDownloadOwner(const QString& downloadOwner);

signals:
    void stateChanged();
    /// The signed-in session is about to end (signed out, or ended by the
    /// server). The client and its session are still there, so whatever must
    /// reach the account first (the last watched position) can be sent now.
    void ending();
    /// The signed-in person's id became known (or was forgotten).
    void accountIdChanged();
    /// The session's download partition changed (named, or the session
    /// that had one ended).
    void downloadOwnerChanged();
    /// The session ended on the server's say (not the person's): the
    /// provider refused the refresh, or there was no way to refresh.
    void sessionEnded();

private:
    struct RestoreRun;

    void readSavedServer(const std::shared_ptr<RestoreRun>& run);
    void forgetForeignSessions(const std::shared_ptr<RestoreRun>& run, std::size_t addonIndex);
    void tryOidc(const std::shared_ptr<RestoreRun>& run);
    void tryLocal(const std::shared_ptr<RestoreRun>& run);
    void tryAddon(const std::shared_ptr<RestoreRun>& run, std::size_t addonIndex);
    void finishRestore(const std::shared_ptr<RestoreRun>& run, bool found);
    void enterDevice();

    [[nodiscard]] TokenProvider* tokens() const;
    void bindClient();
    void endSession();

    QString builtInServerUrl_;
    std::shared_ptr<HttpTransport> transport_;
    std::shared_ptr<SecretStore> store_;
    std::shared_ptr<LocalAuth> local_;
    std::shared_ptr<OidcAuth> oidc_;
    std::vector<std::unique_ptr<SignInAddon>> addons_;
    State state_ = State::Starting;
    Kind kind_ = Kind::None;
    QString addonMode_;
    QString accountId_;
    std::unique_ptr<HaloClient> client_;
    /// Signed in, the backend pages use: the client, with the account's own
    /// add-ons asked from this device. Declared after the client it points
    /// to, so it goes first.
    std::unique_ptr<AccountBackend> account_;
    QSet<QString> turnedOffAddons_;
    device::DeviceMode* device_ = nullptr;
};

}  // namespace halo::core
