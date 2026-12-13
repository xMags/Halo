#include "update/UpdateController.h"

#include <QLoggingCategory>
#include <QMetaObject>
#include <QThread>

#include <mutex>
#include <utility>

namespace halo::app {

namespace {

Q_LOGGING_CATEGORY(lcUpdates, "halo.update")

/// How long the GUI thread waits, as this object goes, for a call under way
/// on the updater's thread before leaving it to the end of the process.
constexpr unsigned long kQuitWaitMilliseconds = 2000;

}  // namespace

/// What the updater's thread shares with this object: the updater, and the
/// receiver of its results, which this object clears as it goes. A result is
/// posted only while the mutex is held and the receiver is set, so it never
/// reaches an object that is gone.
struct UpdateController::Shared {
    std::unique_ptr<platform::Updater> updater;
    std::mutex mutex;
    UpdateController* receiver = nullptr;

    /// Runs `deliver(receiver)` on the GUI thread. Once the receiver is gone
    /// nothing is posted, and what was posted before is discarded with it.
    template <typename Deliver>
    void reply(Deliver deliver) {
        const std::lock_guard lock(mutex);
        if (receiver == nullptr) {
            return;
        }
        QMetaObject::invokeMethod(
            receiver,
            [target = receiver, deliver = std::move(deliver)]() mutable { deliver(*target); },
            Qt::QueuedConnection);
    }
};

UpdateController::UpdateController(std::unique_ptr<platform::Updater> updater, Options options,
                                   QObject* parent)
    : QObject(parent), shared_(std::make_shared<Shared>()), options_(options) {
    shared_->updater = std::move(updater);
    shared_->receiver = this;
    if (!shared_->updater || !shared_->updater->available()) {
        return;
    }
    state_ = State::Idle;
    thread_ = new QThread;  // NOLINT(cppcoreguidelines-owning-memory): see the destructor.
    thread_->setObjectName(QStringLiteral("halo-updates"));
    threadContext_ = new QObject;  // NOLINT(cppcoreguidelines-owning-memory): see the destructor.
    threadContext_->moveToThread(thread_);
    thread_->start();
    timer_.setSingleShot(true);
    connect(&timer_, &QTimer::timeout, this, &UpdateController::beginCheck);
}

UpdateController::~UpdateController() {
    {
        const std::lock_guard lock(shared_->mutex);
        shared_->receiver = nullptr;
    }
    if (thread_ == nullptr) {
        return;
    }
    thread_->quit();
    if (thread_->wait(kQuitWaitMilliseconds)) {
        delete threadContext_;  // NOLINT(cppcoreguidelines-owning-memory)
        delete thread_;         // NOLINT(cppcoreguidelines-owning-memory)
        return;
    }
    // A call that cannot be stopped is still running (a download). The thread
    // and its context are left to the end of the process, which is near:
    // deleting a running thread would end the process at once.
    qCInfo(lcUpdates) << "an update call is still running as the app quits; leaving it";
}

void UpdateController::start() {
    if (state_ == State::Unavailable) {
        return;
    }
    timer_.start(options_.firstCheck);
}

void UpdateController::checkNow() {
    switch (state_) {
    case State::Idle:
    case State::UpToDate:
    case State::CheckFailed:
    case State::DownloadFailed:
        beginCheck();
        return;
    case State::Unavailable:
    case State::Checking:
    case State::Downloading:
    case State::Ready:
    case State::Restarting:
    case State::RestartFailed:
        return;
    }
}

void UpdateController::restartToUpdate() {
    if ((state_ != State::Ready && state_ != State::RestartFailed) || !offer_) {
        return;
    }
    timer_.stop();
    setState(State::Restarting);
    const std::uint64_t request = ++request_;
    post([shared = shared_, request, offer = *offer_] {
        core::Result<void> result = shared->updater->restartInto(offer);
        shared->reply([request, result = std::move(result)](UpdateController& receiver) mutable {
            receiver.restartStarted(request, std::move(result));
        });
    });
}

void UpdateController::setState(State state) {
    state_ = state;
    emit changed();
}

template <typename Job>
void UpdateController::post(Job job) {
    QMetaObject::invokeMethod(
        threadContext_,
        [job = std::move(job)]() mutable { job(); },
        Qt::QueuedConnection);
}

void UpdateController::beginCheck() {
    timer_.stop();
    setState(State::Checking);
    const std::uint64_t request = ++request_;
    post([shared = shared_, request] {
        auto result = shared->updater->check();
        shared->reply([request, result = std::move(result)](UpdateController& receiver) mutable {
            receiver.checked(request, std::move(result));
        });
    });
}

void UpdateController::checked(std::uint64_t request,
                               core::Result<std::optional<platform::UpdateOffer>> result) {
    if (request != request_) {
        return;
    }
    if (!result) {
        qCWarning(lcUpdates).noquote() << core::describe(result.error());
        setState(State::CheckFailed);
        timer_.start(options_.interval);
        return;
    }
    if (!result->has_value()) {
        qCInfo(lcUpdates) << "up to date";
        setState(State::UpToDate);
        timer_.start(options_.interval);
        return;
    }
    offer_ = std::move(**result);
    qCInfo(lcUpdates).noquote() << "release" << offer_->version << "found; downloading";
    beginDownload();
}

void UpdateController::beginDownload() {
    progress_ = 0;
    setState(State::Downloading);
    const std::uint64_t request = ++request_;
    post([shared = shared_, request, offer = *offer_] {
        const std::function<void(int)> progress = [shared, request](int percent) {
            shared->reply([request, percent](UpdateController& receiver) {
                if (request != receiver.request_ || receiver.state_ != State::Downloading ||
                    percent == receiver.progress_) {
                    return;
                }
                receiver.progress_ = percent;
                emit receiver.changed();
            });
        };
        core::Result<void> result = shared->updater->download(offer, progress);
        shared->reply([request, result = std::move(result)](UpdateController& receiver) mutable {
            receiver.downloaded(request, std::move(result));
        });
    });
}

void UpdateController::downloaded(std::uint64_t request, core::Result<void> result) {
    if (request != request_) {
        return;
    }
    if (!result) {
        qCWarning(lcUpdates).noquote() << core::describe(result.error());
        setState(State::DownloadFailed);
        timer_.start(options_.interval);
        return;
    }
    qCInfo(lcUpdates).noquote() << "release" << offer_->version << "is ready";
    progress_ = 100;
    // Nothing newer is looked for until the app restarts into this one.
    setState(State::Ready);
}

void UpdateController::restartStarted(std::uint64_t request, core::Result<void> result) {
    if (request != request_) {
        return;
    }
    if (!result) {
        qCWarning(lcUpdates).noquote() << core::describe(result.error());
        setState(State::RestartFailed);
        return;
    }
    emit quitRequested();
}

}  // namespace halo::app
