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

public:
    explicit AppSession(core::SessionManager& manager, QObject* parent = nullptr);

    [[nodiscard]] core::SessionManager& manager() noexcept { return manager_; }
    [[nodiscard]] bool showApp() const;
    [[nodiscard]] bool starting() const;
    [[nodiscard]] QString serverUrl() const { return manager_.serverUrl(); }
    [[nodiscard]] QString accountName() const { return accountName_; }
    [[nodiscard]] QString accountLabel() const { return accountLabel_; }
    [[nodiscard]] const std::optional<core::Me>& me() const noexcept { return me_; }

    /// Holds the app back while the sign-in page shows its last moment.
    void setHolding(bool holding);

    /// Looks for a saved session. Call once at start.
    Q_INVOKABLE void restore();
    Q_INVOKABLE void signOut();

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

private:
    core::SessionManager& manager_;
    std::optional<core::Me> me_;
    QString accountName_;
    QString accountLabel_;
    bool holding_ = false;
    quint64 generation_ = 0;
    /// Asks for the account again after a failed attempt.
    QTimer retry_;
    int failedAttempts_ = 0;
};

}  // namespace halo::app
