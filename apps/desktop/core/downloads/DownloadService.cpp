#include "downloads/DownloadService.h"

#include <QMetaObject>
#include <QStorageInfo>

#include <algorithm>

namespace halo::core::downloads {

DownloadService::DownloadService(DownloadEngine::Options options, QObject* parent)
    : QObject(parent) {
    anchor_.moveToThread(&thread_);
    thread_.setObjectName(QStringLiteral("halo-downloads"));
    thread_.start();
    // The engine is built on its own thread so its network manager, timers and
    // sockets belong to it.
    QMetaObject::invokeMethod(
        &anchor_,
        [this, options = std::move(options)]() mutable {
            engine_ =
                new DownloadEngine(std::move(options));  // NOLINT(cppcoreguidelines-owning-memory)
            // `anchor_` as the context keeps these on the engine thread, so the
            // copy is taken while the engine is not changing it. The service's
            // own signals then reach GUI-thread receivers queued.
            connect(engine_, &DownloadEngine::changed, &anchor_, [this](const QString& jobId) {
                publish();
                emit changed(jobId);
            });
            connect(engine_, &DownloadEngine::removed, &anchor_, [this](const QString& jobId) {
                publish();
                emit removed(jobId);
            });
            connect(engine_, &DownloadEngine::deletionIncomplete, &anchor_,
                    [this](const QString& jobId) { emit deletionIncomplete(jobId); });
            publish();
        },
        Qt::BlockingQueuedConnection);
}

DownloadService::~DownloadService() {
    // The engine saves its index as it goes away, on its own thread.
    QMetaObject::invokeMethod(
        &anchor_,
        [this] {
            // A signal the engine sends while stopping must not publish from
            // an engine that is half destroyed.
            QObject::disconnect(engine_, nullptr, &anchor_, nullptr);
            delete engine_;  // NOLINT(cppcoreguidelines-owning-memory)
            engine_ = nullptr;
        },
        Qt::BlockingQueuedConnection);
    thread_.quit();
    thread_.wait();
}

void DownloadService::publish() {
    constexpr qint64 kFreeSpaceIntervalMs = 1000;
    QHash<QString, Record> records;
    for (const Record& record : engine_->snapshot()) {
        records.insert(record.jobId, record);
    }
    const QString root = engine_->downloadRoot();
    // Measured outside the lock: the GUI thread reads the last figure
    // meanwhile instead of waiting on the drive.
    std::optional<std::optional<quint64>> free;
    if (root != measuredRoot_ || !measured_.isValid() ||
        measured_.hasExpired(kFreeSpaceIntervalMs)) {
        const QStorageInfo volume(root);
        free.emplace();
        if (volume.isValid() && volume.isReady() && volume.bytesAvailable() >= 0) {
            free->emplace(static_cast<quint64>(volume.bytesAvailable()));
        }
        measuredRoot_ = root;
        measured_.start();
    }
    const std::lock_guard lock(mutex_);
    records_ = std::move(records);
    root_ = root;
    roots_ = engine_->approvedRoots();
    if (free.has_value()) {
        freeBytes_ = *free;
    }
}

template <typename Result>
Result DownloadService::onEngine(const std::function<Result(DownloadEngine&)>& work) const {
    std::optional<Result> result;
    QMetaObject::invokeMethod(
        &anchor_, [this, &work, &result] { result.emplace(work(*engine_)); },
        Qt::BlockingQueuedConnection);
    return std::move(*result);
}

void DownloadService::postToEngine(std::function<void(DownloadEngine&)> work) {
    QMetaObject::invokeMethod(
        &anchor_, [this, work = std::move(work)] { work(*engine_); }, Qt::QueuedConnection);
}

bool DownloadService::setDownloadRoot(const QString& root) {
    return onEngine<bool>([this, &root](DownloadEngine& engine) {
        const bool changedRoot = engine.setDownloadRoot(root);
        // The folders are read from the copy: it must name the new one now,
        // not after the next download event.
        publish();
        return changedRoot;
    });
}

QString DownloadService::downloadRoot() const {
    const std::lock_guard lock(mutex_);
    return root_;
}

std::optional<quint64> DownloadService::freeBytes() const {
    const std::lock_guard lock(mutex_);
    return freeBytes_;
}

QStringList DownloadService::approvedRoots() const {
    const std::lock_guard lock(mutex_);
    return roots_;
}

void DownloadService::attachSubtitle(const QString& jobId, const SubtitleRequest& subtitle) {
    postToEngine(
        [jobId, subtitle](DownloadEngine& engine) { engine.attachSubtitle(jobId, subtitle); });
}

std::optional<QString> DownloadService::subtitleFile(const QString& jobId) const {
    return onEngine<std::optional<QString>>(
        [&jobId](DownloadEngine& engine) { return engine.subtitleFile(jobId); });
}

QList<Record> DownloadService::list(const QString& accountKey) const {
    QList<Record> list;
    {
        const std::lock_guard lock(mutex_);
        for (const Record& record : records_) {
            // A finished download being replaced stays out of the list until
            // its replacement is whole, as the engine's own list keeps it.
            if (record.accountKey == accountKey && !record.pendingDeletion &&
                record.replacedBy.isEmpty()) {
                list.append(record);
            }
        }
    }
    std::ranges::sort(list, [](const Record& a, const Record& b) {
        return a.createdAt != b.createdAt ? a.createdAt < b.createdAt : a.jobId < b.jobId;
    });
    return list;
}

std::optional<Record> DownloadService::find(const QString& jobId) const {
    const std::lock_guard lock(mutex_);
    const auto found = records_.constFind(jobId);
    return found == records_.constEnd() ? std::nullopt : std::optional(*found);
}

StartOutcome DownloadService::start(StartRequest request, const QString& accountKey) {
    return onEngine<StartOutcome>([&request, &accountKey](DownloadEngine& engine) {
        return engine.start(std::move(request), accountKey);
    });
}

void DownloadService::pause(const QString& jobId) {
    postToEngine([jobId](DownloadEngine& engine) { engine.pause(jobId); });
}

void DownloadService::resume(const QString& jobId) {
    postToEngine([jobId](DownloadEngine& engine) { engine.resume(jobId); });
}

void DownloadService::remove(const QString& jobId) {
    postToEngine([jobId](DownloadEngine& engine) { engine.remove(jobId); });
}

void DownloadService::cancel(const QString& jobId) {
    postToEngine([jobId](DownloadEngine& engine) { engine.cancel(jobId); });
}

void DownloadService::reconcileFiles() {
    postToEngine([](DownloadEngine& engine) { engine.reconcileFiles(); });
}

void DownloadService::setLandscapeArtwork(const QString& jobId, const QString& url) {
    postToEngine(
        [jobId, url](DownloadEngine& engine) { engine.setLandscapeArtwork(jobId, url); });
}

void DownloadService::setActiveAccount(const QString& accountKey) {
    postToEngine([accountKey](DownloadEngine& engine) { engine.setActiveAccount(accountKey); });
}

void DownloadService::adoptAccount(const QString& from, const QString& to) {
    static_cast<void>(onEngine<bool>([&from, &to](DownloadEngine& engine) {
        engine.adoptAccount(from, to);
        return true;
    }));
}

std::optional<QString> DownloadService::playableFile(const QString& jobId) const {
    return onEngine<std::optional<QString>>(
        [&jobId](DownloadEngine& engine) { return engine.playableFile(jobId); });
}

}  // namespace halo::core::downloads
