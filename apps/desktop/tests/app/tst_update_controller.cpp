#include "update/UpdateController.h"
#include "update/Updater.h"

#include <QSignalSpy>
#include <QTest>

#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>

using halo::app::UpdateController;
using halo::core::Error;
using halo::core::ErrorKind;
using halo::core::Result;
using halo::platform::UpdateOffer;
using State = UpdateController::State;

namespace {

/// What the fake updater answers; set by the test, read on the updater's
/// thread.
struct Script {
    std::mutex mutex;
    bool available = true;
    Result<std::optional<UpdateOffer>> check = std::optional<UpdateOffer>{};
    Result<void> download = {};
    Result<void> restart = {};
    int checks = 0;
    int downloads = 0;
    int restarts = 0;
    /// Holds `download` until `release` is called.
    bool holdDownload = false;
    bool released = false;
    std::condition_variable releasedChanged;
};

class FakeUpdater final : public halo::platform::Updater {
public:
    explicit FakeUpdater(std::shared_ptr<Script> script) : script_(std::move(script)) {}

    [[nodiscard]] bool available() const override {
        const std::lock_guard lock(script_->mutex);
        return script_->available;
    }

    [[nodiscard]] QString installedVersion() const override { return QStringLiteral("2.0.0"); }

    [[nodiscard]] Result<std::optional<UpdateOffer>> check() override {
        const std::lock_guard lock(script_->mutex);
        ++script_->checks;
        return script_->check;
    }

    [[nodiscard]] Result<void> download(const UpdateOffer& /*offer*/,
                                        const std::function<void(int)>& progress) override {
        progress(40);
        std::unique_lock lock(script_->mutex);
        ++script_->downloads;
        if (script_->holdDownload) {
            script_->releasedChanged.wait(lock, [this] { return script_->released; });
        }
        return script_->download;
    }

    [[nodiscard]] Result<void> restartInto(const UpdateOffer& /*offer*/) override {
        const std::lock_guard lock(script_->mutex);
        ++script_->restarts;
        return script_->restart;
    }

private:
    std::shared_ptr<Script> script_;
};

UpdateOffer offerOf(const QString& version) {
    UpdateOffer offer;
    offer.version = version;
    offer.bytes = 1000;
    return offer;
}

/// Checks only when asked: the timers never fire during a test.
UpdateController::Options manual() {
    return {std::chrono::hours(1), std::chrono::hours(1)};
}

}  // namespace

// The update flow as the interface sees it: a check, a download in the
// background, a restart when asked, and every failure leaving a way on.
class UpdateControllerTest : public QObject {
    Q_OBJECT

private slots:
    void aCopyTheInstallerDidNotInstallIsNeverUpdated() {
        const auto script = std::make_shared<Script>();
        script->available = false;
        UpdateController updates(std::make_unique<FakeUpdater>(script), manual());
        QCOMPARE(updates.state(), State::Unavailable);
        updates.checkNow();
        QCOMPARE(updates.state(), State::Unavailable);
        QCOMPARE(script->checks, 0);

        const UpdateController none(nullptr, manual());
        QCOMPARE(none.state(), State::Unavailable);
    }

    void nothingNewerIsUpToDate() {
        const auto script = std::make_shared<Script>();
        UpdateController updates(std::make_unique<FakeUpdater>(script), manual());
        QCOMPARE(updates.state(), State::Idle);
        updates.checkNow();
        QCOMPARE(updates.state(), State::Checking);
        QTRY_COMPARE(updates.state(), State::UpToDate);
        QCOMPARE(script->downloads, 0);
    }

    void aNewerReleaseIsDownloadedThenReady() {
        const auto script = std::make_shared<Script>();
        script->check = std::optional<UpdateOffer>{offerOf(QStringLiteral("2.1.0"))};
        UpdateController updates(std::make_unique<FakeUpdater>(script), manual());
        updates.checkNow();
        QTRY_COMPARE(updates.state(), State::Ready);
        QCOMPARE(updates.version(), QStringLiteral("2.1.0"));
        QCOMPARE(updates.progress(), 100);
        QCOMPARE(script->downloads, 1);

        // Once one is ready, nothing more is looked for.
        updates.checkNow();
        QCOMPARE(updates.state(), State::Ready);
    }

    void progressArrivesWhileDownloading() {
        const auto script = std::make_shared<Script>();
        script->check = std::optional<UpdateOffer>{offerOf(QStringLiteral("2.1.0"))};
        script->holdDownload = true;
        UpdateController updates(std::make_unique<FakeUpdater>(script), manual());
        updates.checkNow();
        QTRY_COMPARE(updates.state(), State::Downloading);
        QTRY_COMPARE(updates.progress(), 40);
        {
            const std::lock_guard lock(script->mutex);
            script->released = true;
        }
        script->releasedChanged.notify_all();
        QTRY_COMPARE(updates.state(), State::Ready);
    }

    void aFailedCheckCanBeTriedAgain() {
        const auto script = std::make_shared<Script>();
        script->check = std::unexpected(Error{ErrorKind::Network, QStringLiteral("offline")});
        UpdateController updates(std::make_unique<FakeUpdater>(script), manual());
        updates.checkNow();
        QTRY_COMPARE(updates.state(), State::CheckFailed);
        {
            const std::lock_guard lock(script->mutex);
            script->check = std::optional<UpdateOffer>{};
        }
        updates.checkNow();
        QTRY_COMPARE(updates.state(), State::UpToDate);
        QCOMPARE(script->checks, 2);
    }

    void aFailedDownloadIsDownloadFailed() {
        const auto script = std::make_shared<Script>();
        script->check = std::optional<UpdateOffer>{offerOf(QStringLiteral("2.1.0"))};
        script->download = std::unexpected(Error{ErrorKind::Network, QStringLiteral("cut off")});
        UpdateController updates(std::make_unique<FakeUpdater>(script), manual());
        updates.checkNow();
        QTRY_COMPARE(updates.state(), State::DownloadFailed);
        QCOMPARE(updates.version(), QStringLiteral("2.1.0"));
    }

    void restartingAsksTheAppToQuit() {
        const auto script = std::make_shared<Script>();
        script->check = std::optional<UpdateOffer>{offerOf(QStringLiteral("2.1.0"))};
        UpdateController updates(std::make_unique<FakeUpdater>(script), manual());
        const QSignalSpy quit(&updates, &UpdateController::quitRequested);
        updates.restartToUpdate();  // Nothing is ready yet.
        QCOMPARE(updates.state(), State::Idle);
        updates.checkNow();
        QTRY_COMPARE(updates.state(), State::Ready);
        updates.restartToUpdate();
        QCOMPARE(updates.state(), State::Restarting);
        QTRY_COMPARE(quit.count(), 1);
        QCOMPARE(script->restarts, 1);
    }

    void aFailedRestartCanBeTriedAgain() {
        const auto script = std::make_shared<Script>();
        script->check = std::optional<UpdateOffer>{offerOf(QStringLiteral("2.1.0"))};
        script->restart = std::unexpected(Error{ErrorKind::Storage, QStringLiteral("no updater")});
        UpdateController updates(std::make_unique<FakeUpdater>(script), manual());
        const QSignalSpy quit(&updates, &UpdateController::quitRequested);
        updates.checkNow();
        QTRY_COMPARE(updates.state(), State::Ready);
        updates.restartToUpdate();
        QTRY_COMPARE(updates.state(), State::RestartFailed);
        QCOMPARE(quit.count(), 0);
        {
            const std::lock_guard lock(script->mutex);
            script->restart = {};
        }
        updates.restartToUpdate();
        QTRY_COMPARE(quit.count(), 1);
    }

    void goingWhileADownloadRunsDoesNotWaitForIt() {
        const auto script = std::make_shared<Script>();
        script->check = std::optional<UpdateOffer>{offerOf(QStringLiteral("2.1.0"))};
        script->holdDownload = true;
        auto updates = std::make_unique<UpdateController>(std::make_unique<FakeUpdater>(script),
                                                          manual());
        updates->checkNow();
        QTRY_COMPARE(updates->state(), State::Downloading);
        updates.reset();  // Returns after its short wait; the download is left running.
        // Its result arrives after the controller is gone, and goes nowhere.
        {
            const std::lock_guard lock(script->mutex);
            script->released = true;
        }
        script->releasedChanged.notify_all();
        QTest::qWait(50);
    }
};

QTEST_GUILESS_MAIN(UpdateControllerTest)
#include "tst_update_controller.moc"
