#pragma once

#include "api/HaloClient.h"
#include "auth/LoopbackListener.h"
#include "auth/SessionManager.h"
#include "auth/SignInAddon.h"
#include "auth/UrlOpener.h"

#include <QObject>
#include <QSettings>
#include <QString>
#include <QtQml/qqmlregistration.h>

#include <memory>

namespace halo::app {

class AppSession;

/// What the sign-in page shows and does. The built-in server decides the
/// first step: a browser method (its OIDC provider, or a sign-in add-on this
/// build carries), its own accounts, or a mode this build lacks. The form for
/// a server of the person's own is reachable from every resting step and
/// returns to the one it was opened from.
///
/// Every asynchronous step is tagged with an attempt number, so a cancelled
/// or superseded attempt can never overwrite a newer one. GUI thread only.
class SignInController : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the application")

    Q_PROPERTY(Step step READ step NOTIFY stepChanged FINAL)
    /// One line the current form or button shows in red; empty for none.
    Q_PROPERTY(QString error READ error NOTIFY stepChanged FINAL)
    /// The technical detail of an `Unreachable` step.
    Q_PROPERTY(QString detail READ detail NOTIFY stepChanged FINAL)
    /// The sign-in mode named by an `Unsupported` step.
    Q_PROPERTY(QString unsupportedMode READ unsupportedMode NOTIFY stepChanged FINAL)
    /// The browser button's text: "Continue in browser", or the add-on's.
    Q_PROPERTY(QString browserLabel READ browserLabel NOTIFY stepChanged FINAL)
    /// What the custom form's way back reads, such as "Sign in with Magneto instead".
    Q_PROPERTY(QString backLabel READ backLabel NOTIFY stepChanged FINAL)
    /// The link the browser was sent to, once it has it.
    Q_PROPERTY(QString authUrl READ authUrl NOTIFY authUrlChanged FINAL)
    Q_PROPERTY(QString accountName READ accountName NOTIFY stepChanged FINAL)
    Q_PROPERTY(QString accountLabel READ accountLabel NOTIFY stepChanged FINAL)
    /// The last self-hosted server signed in to, offered again next time.
    Q_PROPERTY(QString lastServer READ lastServer NOTIFY stepChanged FINAL)
    Q_PROPERTY(QString builtInServer READ builtInServer CONSTANT FINAL)

public:
    enum class Step {
        Discovering,
        Unreachable,
        Unsupported,
        Local,
        Browser,
        Custom,
        WaitingLocal,
        WaitingBrowser,
        SignedIn,
        Declined,
        Expired,
    };
    Q_ENUM(Step)

    /// How long "You're all set" stays up before the library opens.
    static constexpr int kSignedInDwellMilliseconds = 1200;
    /// The support page "Need help?" opens.
    static inline const QString kHelpUrl = QStringLiteral("https://lastprojects.com/docs/halo");

    /// `callbackPort` is the loopback port browser sign-ins listen on (0
    /// takes any free one, for tests). Everything passed in outlives this.
    SignInController(AppSession& session, std::shared_ptr<core::HttpTransport> transport,
                     core::UrlOpener& opener, QSettings& settings,
                     quint16 callbackPort = core::LoopbackListener::kCallbackPort,
                     QObject* parent = nullptr);
    ~SignInController() override;

    [[nodiscard]] Step step() const noexcept { return step_; }
    [[nodiscard]] QString error() const { return error_; }
    [[nodiscard]] QString detail() const { return detail_; }
    [[nodiscard]] QString unsupportedMode() const { return unsupportedMode_; }
    [[nodiscard]] QString browserLabel() const;
    [[nodiscard]] QString backLabel() const;
    [[nodiscard]] QString authUrl() const { return authUrl_; }
    [[nodiscard]] QString accountName() const { return accountName_; }
    [[nodiscard]] QString accountLabel() const { return accountLabel_; }
    [[nodiscard]] QString lastServer() const;
    [[nodiscard]] QString builtInServer() const;

    /// Asks the built-in server how it signs people in.
    Q_INVOKABLE void discover();
    /// The built-in server's own accounts.
    Q_INVOKABLE void submitLocal(const QString& username, const QString& password);
    /// A self-hosted server's accounts. Its sign-in mode is checked first, so
    /// a server that signs in through a web page says so instead of refusing
    /// the password as if it were wrong.
    Q_INVOKABLE void submitCustom(const QString& server, const QString& username,
                                  const QString& password);
    /// A self-hosted server's single sign-on: its provider opens in the
    /// browser. A server without it says how it signs in instead.
    Q_INVOKABLE void submitCustomSingleSignOn(const QString& server);
    Q_INVOKABLE void startBrowser();
    Q_INVOKABLE void cancelBrowser();
    Q_INVOKABLE void openCustom();
    Q_INVOKABLE void closeCustom();
    Q_INVOKABLE void openAuthUrl();
    Q_INVOKABLE void openHelp();

signals:
    void stepChanged();
    void authUrlChanged();
    /// A session began or ended: the forms empty their fields, so a typed
    /// password is not kept while the app is in use.
    void formsCleared();

private:
    /// A step to rest at after a form is closed or a wait is cancelled.
    struct Resting {
        Step step = Step::Discovering;
        QString error;
        QString detail;
        QString unsupportedMode;
    };

    /// How the server signs people in, as far as this build can use it.
    struct Method {
        enum class Kind { None, Oidc, Addon } kind = Kind::None;
        core::AuthConfig config;
        QString addonMode;
    };

    void setStep(Step step, const QString& error = {});
    void restAt(const Resting& resting);
    [[nodiscard]] Resting settled(const Resting& resting) const;
    void finish(quint64 attempt, core::SessionManager::Kind kind, const QString& addonMode);
    void failedBrowser(const core::SignInFailure& failure);
    /// Signs in to a server of the person's own through its single sign-on
    /// provider, in the browser.
    void startCustomBrowser(quint64 attempt, const QString& server,
                            const core::AuthConfig& config);
    /// What the custom form says after such a sign-in failed; empty when
    /// the person cancelled it.
    [[nodiscard]] static QString customBrowserMessage(const core::SignInFailure& failure);
    /// Follows the session: when it ends, the page starts over.
    void sessionChanged();
    [[nodiscard]] core::SignInAddon* addon() const;

    AppSession& session_;
    std::shared_ptr<core::HttpTransport> transport_;
    core::UrlOpener& opener_;
    QSettings& settings_;
    quint16 callbackPort_;
    std::unique_ptr<core::HaloClient> anonymous_;

    Step step_ = Step::Discovering;
    QString error_;
    QString detail_;
    QString unsupportedMode_;
    QString authUrl_;
    QString accountName_;
    QString accountLabel_;
    Method method_;
    /// Where the custom form goes back to.
    Resting customBack_;
    /// What asking the server found, once it has answered.
    std::optional<Resting> discovered_;
    quint64 attempt_ = 0;
    quint64 discovery_ = 0;
    /// Whether the session was signed in when it last changed.
    bool signedIn_ = false;
    /// Whether the browser wait is for a server of the person's own, whose
    /// form it goes back to.
    bool customBrowser_ = false;
    core::Call call_;
};

}  // namespace halo::app
