#pragma once

#include <QObject>
#include <QString>
#include <QTimer>

namespace halo::app {
class AppSession;
class SignInController;
}  // namespace halo::app

namespace halo::diagnostics {

/// A scripted check of signing in, run inside the real app against a server
/// (the fixture server, `admin` / `fixture-pass`), one phase per launch so
/// that "still signed in after a restart" is a real restart:
///
///   signin    signs in through the sign-in controller and waits for the app
///   restore   expects the saved session to bring the app up by itself
///   signout   signs out and expects to be signed out
///   none      expects no saved session after the start-up look for one
///
/// Prints one `SMOKE` line and exits 0 when the phase held, 1 when it did
/// not. The session is kept in the system credential store under the app's
/// own service name, so `signout` also leaves the machine as it found it.
class AuthSmoke : public QObject {
    Q_OBJECT

public:
    AuthSmoke(QString phase, app::AppSession& session, app::SignInController& signIn,
              QObject* parent = nullptr);

private:
    void poll();
    void finish(bool passed, const QString& detail);

    QString phase_;
    app::AppSession& session_;
    app::SignInController& signIn_;
    QTimer ticker_;
    int elapsed_ = 0;
    bool submitted_ = false;
};

}  // namespace halo::diagnostics
