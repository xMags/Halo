#pragma once

#include "auth/SessionManager.h"

#include <QObject>
#include <QString>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

namespace halo::app {

/// Who is signed in, for the pages. Wraps the session manager: the pages see
/// a state, the account's name and caption, and a way to sign out.
class AppSession : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the application")

    /// Whether the app itself (not the sign-in page) should show: signed in,
    /// and the sign-in page is done with its "You're all set" moment.
    Q_PROPERTY(bool showApp READ showApp NOTIFY showAppChanged FINAL)
    /// Whether the first look for a saved session is still going.
    Q_PROPERTY(bool starting READ starting NOTIFY showAppChanged FINAL)
    Q_PROPERTY(QString serverUrl READ serverUrl NOTIFY accountChanged FINAL)
    Q_PROPERTY(QString accountName READ accountName NOTIFY accountChanged FINAL)
    /// The mono caption under the name, such as `ADMIN · HALO ACCOUNT`.
    Q_PROPERTY(QString accountLabel READ accountLabel NOTIFY accountChanged FINAL)
    /// Halo is used without an account: everything is kept on this PC.
    Q_PROPERTY(bool withoutAccount READ withoutAccount NOTIFY showAppChanged FINAL)
    /// The sign-in page is open over Halo without an account.
    Q_PROPERTY(bool signingIn READ signingIn NOTIFY showAppChanged FINAL)
    /// Halo without an account is getting ready (the built-in add-ons go in).
    Q_PROPERTY(bool preparingWithoutAccount READ preparingWithoutAccount NOTIFY showAppChanged FINAL)
    /// Whether this build offers Halo without an account.
    Q_PROPERTY(bool offersWithoutAccount READ offersWithoutAccount CONSTANT FINAL)

public:
    explicit AppSession(core::SessionManager& manager, QObject* parent = nullptr);

    [[nodiscard]] core::SessionManager& manager() noexcept { return manager_; }
    [[nodiscard]] bool showApp() const;
    [[nodiscard]] bool starting() const;
    [[nodiscard]] QString serverUrl() const { return manager_.serverUrl(); }
    [[nodiscard]] QString accountName() const { return accountName_; }
    [[nodiscard]] QString accountLabel() const { return accountLabel_; }
    [[nodiscard]] const std::optional<core::Me>& me() const noexcept { return me_; }
    [[nodiscard]] bool withoutAccount() const;
    [[nodiscard]] bool signingIn() const noexcept { return signingIn_; }
    [[nodiscard]] bool offersWithoutAccount() const;
    [[nodiscard]] bool preparingWithoutAccount() const noexcept { return startingWithoutAccount_; }

    /// Holds the app back while the sign-in page shows its last moment.
    void setHolding(bool holding);

    /// Looks for a saved session. Call once at start.
    Q_INVOKABLE void restore();
    Q_INVOKABLE void signOut();
    /// Starts (or resumes) Halo without an account.
    Q_INVOKABLE void continueWithoutAccount();
    /// Opens the sign-in page over Halo without an account.
    Q_INVOKABLE void startSignIn();
    /// Leaves the sign-in page for Halo without an account, as it was.
    Q_INVOKABLE void cancelSignIn();
    /// Says which add-ons of this PC could not be added to the account.
    void reportAddonsNotMoved(const QStringList& names);

    /// Reads the signed-in account (name, caption, and the id that names its
    /// downloads); called after a sign-in and after a restore. Asked again,
    /// less and less often, until the server answers: a start without the
    /// network learns the account once the network is back.
    void loadAccount();

signals:
    void showAppChanged();
    void accountChanged();
    /// The session ended on the server's say, not the person's.
    void endedByServer();
    /// Halo without an account could not start; `message` says why.
    void withoutAccountFailed(const QString& message);
    /// Something the person should read once, in a dialog.
    void notice(const QString& title, const QString& body);

private:
    core::SessionManager& manager_;
    std::optional<core::Me> me_;
    QString accountName_;
    QString accountLabel_;
    bool holding_ = false;
    bool signingIn_ = false;
    bool startingWithoutAccount_ = false;
    quint64 generation_ = 0;
    /// Asks for the account again after a failed attempt.
    QTimer retry_;
    int failedAttempts_ = 0;
};

}  // namespace halo::app
