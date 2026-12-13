#pragma once

#include "update/OldInstall.h"

#include <QObject>
#include <QString>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

#include <chrono>
#include <functional>
#include <optional>
#include <thread>

class QSettings;

namespace halo::app {

/// The retired Halo app (1.1.0, installed for all users), when it is still
/// on this PC: the interface asks once whether to remove it, and Settings
/// offers it for as long as it is there. Its own uninstaller leaves its
/// downloads and data behind, and this version cannot use them; so once the
/// uninstall started here has removed the app, they are removed too, on a
/// worker thread. A person who never uninstalls through Halo keeps them.
/// GUI thread only.
class OldAppNotice : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(OldAppNotice)
    QML_UNCREATABLE("Created by the application")

    Q_PROPERTY(bool present READ present NOTIFY changed)
    Q_PROPERTY(QString version READ version NOTIFY changed)
    /// Present, and the person has not been asked yet.
    Q_PROPERTY(bool shouldAsk READ shouldAsk NOTIFY changed)

public:
    /// What this needs from the system.
    struct Platform {
        /// The old app, when it is installed.
        std::function<std::optional<platform::OldInstall>()> find;
        /// Starts its uninstaller.
        std::function<core::Result<void>(const platform::OldInstall&)> uninstall;
        /// Removes its downloads and data; true when nothing is left. Runs
        /// on a worker thread, so it touches nothing of this object.
        std::function<bool()> clean;
    };

    struct Options {
        /// How often the uninstaller's progress is looked at, and for how
        /// long: past that, an app still there was kept.
        std::chrono::milliseconds pollEvery{2000};
        std::chrono::milliseconds pollFor{std::chrono::minutes(10)};
    };

    /// `settings` keeps whether the person was asked and whether an
    /// uninstall was started; it outlives this object.
    OldAppNotice(QSettings& settings, Platform platform, Options options,
                 QObject* parent = nullptr);
    /// Waits for a clean-up that is running (it is safe to repeat, but the
    /// worker must not outlive this object).
    ~OldAppNotice() override;

    OldAppNotice(const OldAppNotice&) = delete;
    OldAppNotice& operator=(const OldAppNotice&) = delete;

    [[nodiscard]] bool present() const { return install_.has_value(); }
    [[nodiscard]] QString version() const { return install_ ? install_->version : QString(); }
    [[nodiscard]] bool shouldAsk() const { return present() && !asked_; }

    /// Looks again, as the uninstaller may have run since.
    Q_INVOKABLE void refresh();
    /// The person has seen the question; it is not asked again.
    Q_INVOKABLE void markAsked();
    /// Starts the old app's uninstaller (Windows asks for administrator
    /// rights). False when it could not be started or was declined. When
    /// the app is gone, its downloads and data are removed too.
    Q_INVOKABLE bool uninstall();

    /// Whether a clean-up is running (for tests).
    [[nodiscard]] bool cleaning() const { return worker_.joinable(); }

signals:
    void changed();
    /// A clean-up finished; `complete` when nothing of the old app is left.
    void cleanedUp(bool complete);

private:
    void watchUninstall();
    void startCleanup();
    void finishCleanup(bool complete);
    void setUninstallStarted(bool started);

    QSettings& settings_;
    Platform platform_;
    Options options_;
    std::optional<platform::OldInstall> install_;
    bool asked_ = false;
    QTimer poll_;
    std::chrono::steady_clock::time_point pollUntil_;
    /// Joined on the GUI thread when it reports back, or by the destructor.
    std::thread worker_;
};

}  // namespace halo::app
