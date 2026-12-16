#pragma once

#include "update/Updater.h"

#include <QObject>
#include <QString>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>

class QThread;

namespace halo::app {

/// The installed app's updates, as the interface shows them: a check a
/// little after start and then every few hours, a newer release downloaded
/// in the background, and a restart into it when the person asks. A release
/// downloaded and never restarted into is applied by the installer the next
/// time the app starts.
///
/// The updater's calls block, so they run on a thread of this object's own,
/// one at a time; their results come back to the GUI thread, and a result
/// that is no longer awaited is dropped. Nothing can stop a call that is
/// under way: when this object goes while one runs (a download, at quit),
/// the thread is left to the end of the process, which ends it. The
/// installer starts over from a partial download the next time.
///
/// GUI thread only.
class UpdateController : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Updates)
    QML_UNCREATABLE("Created by the application")

    Q_PROPERTY(State state READ state NOTIFY changed)
    /// The version on offer, once one is found.
    Q_PROPERTY(QString version READ version NOTIFY changed)
    /// The download's progress, 0 to 100.
    Q_PROPERTY(int progress READ progress NOTIFY changed)

public:
    enum class State {
        /// This copy is not updated (a build folder, a check run, a Linux build
        /// outside its AppImage).
        Unavailable,
        /// Not checked yet.
        Idle,
        Checking,
        UpToDate,
        Downloading,
        /// Downloaded: `restartToUpdate` applies it.
        Ready,
        /// The updater is applying it; the app is about to quit.
        Restarting,
        CheckFailed,
        DownloadFailed,
        RestartFailed,
    };
    Q_ENUM(State)

    struct Options {
        /// The first check, after start: the app's own start comes first.
        std::chrono::milliseconds firstCheck = std::chrono::seconds(30);
        /// Between checks, while nothing has been found.
        std::chrono::milliseconds interval = std::chrono::hours(6);
    };

    /// Never null; an updater that is not `available` makes `Unavailable`.
    UpdateController(std::unique_ptr<platform::Updater> updater, Options options,
                     QObject* parent = nullptr);
    ~UpdateController() override;

    UpdateController(const UpdateController&) = delete;
    UpdateController& operator=(const UpdateController&) = delete;
    UpdateController(UpdateController&&) = delete;
    UpdateController& operator=(UpdateController&&) = delete;

    [[nodiscard]] State state() const { return state_; }
    [[nodiscard]] QString version() const { return offer_ ? offer_->version : QString(); }
    [[nodiscard]] int progress() const { return progress_; }

    /// Starts the checks: the first after `Options::firstCheck`.
    void start();
    /// Checks now (Settings' button). Nothing while one is under way, or once
    /// a release is downloaded.
    Q_INVOKABLE void checkNow();
    /// Hands the downloaded release to the updater, which waits for the app
    /// to quit; `quitRequested` follows. Only in `Ready` (or after a failed
    /// restart, to try again).
    Q_INVOKABLE void restartToUpdate();

signals:
    void changed();
    /// The updater is waiting: close the app now, through its usual path.
    void quitRequested();

private:
    struct Shared;

    void setState(State state);
    /// Runs `job` on the updater's thread.
    template <typename Job>
    void post(Job job);
    void beginCheck();
    void checked(std::uint64_t request, core::Result<std::optional<platform::UpdateOffer>> result);
    void beginDownload();
    void downloaded(std::uint64_t request, core::Result<void> result);
    void restartStarted(std::uint64_t request, core::Result<void> result);

    std::shared_ptr<Shared> shared_;
    QThread* thread_ = nullptr;
    QObject* threadContext_ = nullptr;
    Options options_;
    QTimer timer_;
    State state_ = State::Unavailable;
    std::optional<platform::UpdateOffer> offer_;
    int progress_ = 0;
    /// The request whose answer is awaited; others are dropped.
    std::uint64_t request_ = 0;
};

}  // namespace halo::app
