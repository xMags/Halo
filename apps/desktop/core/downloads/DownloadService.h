#pragma once

#include "downloads/DownloadEngine.h"

#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QThread>

#include <functional>
#include <mutex>
#include <optional>

namespace halo::core::downloads {

/// The download engine on a thread of its own, with its own network manager,
/// so a transfer's disk writes, index saves and vault work never stall the
/// interface. It offers the engine's public calls to the GUI thread:
///
///  - `list`, `find`, `downloadRoot` and `approvedRoots` answer from a copy of
///    the records that the engine thread refreshes before every `changed` and
///    `removed` signal, so they never wait and never see a half-written state.
///  - `pause`, `resume`, `remove` and `attachSubtitle` are queued to the
///    engine thread; their effect arrives as `changed` or `removed`.
///  - `start`, `setDownloadRoot`, `playableFile` and `subtitleFile` need the
///    engine's answer now, so they wait for the engine thread for the length
///    of one call (a few file checks and one small write). Never call them
///    from the engine's own thread.
///
/// `changed` and `removed` are emitted on the engine thread, after the copy is
/// refreshed: connect them with a receiver or context object so they arrive
/// queued on that object's thread. The
/// destructor stops the engine (its index is saved) and joins the thread.
class DownloadService : public QObject {
    Q_OBJECT

public:
    explicit DownloadService(DownloadEngine::Options options, QObject* parent = nullptr);
    ~DownloadService() override;

    [[nodiscard]] bool setDownloadRoot(const QString& root);
    [[nodiscard]] QString downloadRoot() const;
    /// Free space on the download folder's drive, measured on the engine
    /// thread (a network share or a sleeping disk can take a while to say)
    /// at most once a second as downloads change; empty when it cannot be.
    [[nodiscard]] std::optional<quint64> freeBytes() const;
    [[nodiscard]] QStringList approvedRoots() const;

    void attachSubtitle(const QString& jobId, const SubtitleRequest& subtitle);
    [[nodiscard]] std::optional<QString> subtitleFile(const QString& jobId) const;

    [[nodiscard]] QList<Record> list(const QString& accountKey) const;
    [[nodiscard]] std::optional<Record> find(const QString& jobId) const;

    [[nodiscard]] StartOutcome start(StartRequest request, const QString& accountKey);
    void pause(const QString& jobId);
    void resume(const QString& jobId);
    void remove(const QString& jobId);
    /// Stops and deletes a download that is not finished; a finished one stays.
    void cancel(const QString& jobId);
    /// Checks that finished files are still on disk (`DownloadEngine::reconcileFiles`).
    void reconcileFiles();
    void setLandscapeArtwork(const QString& jobId, const QString& url);
    /// Moves one partition's downloads into another (`DownloadEngine::adoptAccount`)
    /// and waits until it is done.
    /// See `DownloadEngine::setActiveAccount`. Queued.
    void setActiveAccount(const QString& accountKey);
    void adoptAccount(const QString& from, const QString& to);

    [[nodiscard]] std::optional<QString> playableFile(const QString& jobId) const;

signals:
    void changed(const QString& jobId);
    void removed(const QString& jobId);
    /// See `DownloadEngine::deletionIncomplete`.
    void deletionIncomplete(const QString& jobId);

private:
    /// Runs `work` on the engine thread and returns its result.
    template <typename Result>
    Result onEngine(const std::function<Result(DownloadEngine&)>& work) const;
    /// Queues `work` to the engine thread.
    void postToEngine(std::function<void(DownloadEngine&)> work);
    /// Engine thread: copies what the GUI thread reads.
    void publish();

    QThread thread_;
    /// Lives on `thread_`; it is where calls to the engine are delivered.
    mutable QObject anchor_;
    /// Created and destroyed on `thread_`.
    DownloadEngine* engine_ = nullptr;

    mutable std::mutex mutex_;
    QHash<QString, Record> records_;
    QString root_;
    QStringList roots_;
    std::optional<quint64> freeBytes_;
    /// Engine thread only: when free space was last measured, and where.
    QElapsedTimer measured_;
    QString measuredRoot_;
};

}  // namespace halo::core::downloads
