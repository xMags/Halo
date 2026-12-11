#pragma once

#include "downloads/DataProtector.h"
#include "downloads/DownloadTypes.h"
#include "downloads/PictureEncoder.h"
#include "downloads/RateWindow.h"
#include "downloads/SegmentPlan.h"
#include "downloads/SegmentTable.h"

#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QTimer>

#include <chrono>
#include <memory>
#include <optional>
#include <variant>

class QNetworkReply;
class QFile;

namespace halo::core::downloads {

/// What asking for a download did. Swapping the saved source of a video is
/// never implicit: the caller asks again with `replaceExisting`.
struct Started {
    Record download;
};
struct AlreadyExists {
    Record download;
};
struct ReplacementRequired {};
struct StartError {
    QString message;
};
using StartOutcome = std::variant<Started, AlreadyExists, ReplacementRequired, StartError>;

/// Saves videos to this device: a queue that runs one transfer at a time,
/// oldest first, over a single connection that resumes by `Range` +
/// `If-Range` (only when the source gave a validator), keeps the file as
/// `<name>.part` until it is whole, and writes an index that survives a
/// restart. A transfer that was under way when the app closed is queued
/// again at launch.
///
/// The URL and headers of a request can carry a debrid key, so they live only
/// in a sealed vault beside the index (`download-requests/<job>.bin`), never
/// in the index. Redirects are followed here, hop by hop, so the source's
/// headers never follow a hop to another origin. GUI thread only: the
/// network is asynchronous and the writes are small.
class DownloadEngine : public QObject {
    Q_OBJECT

public:
    struct Options {
        /// Holds the index and the request vault.
        QString dataDir;
        /// Where new downloads go: a folder per title inside it.
        QString downloadRoot;
        /// The account whose downloads may run, until `setActiveAccount`
        /// names another. Empty: nobody is signed in, and nothing runs.
        QString account;
        /// Folders earlier downloads were saved in: their files are still
        /// the app's to open and to delete, but nothing new goes there.
        QStringList formerRoots;
        /// Outlives the engine.
        const DataProtector* protector = nullptr;
        /// Outlives the engine. Without one no picture is saved beside a video.
        const PictureEncoder* pictures = nullptr;
        /// The longest wait for the first answer, and for the next bytes.
        int firstResponseMs = 60'000;
        int stallMs = 45'000;
        /// Free space that must remain after a download is done.
        quint64 spaceReserve = 64ULL * 1024 * 1024;
        /// How often the index is rewritten while a transfer runs.
        int durableMs = 2'000;
        /// Pause before a transfer is tried again, per attempt.
        int retryDelayMs = 1'000;
        /// Connections one download may use at once; 1 keeps it to a single
        /// connection. More are used only when the source states the size,
        /// gives a validator and serves ranges.
        int maxConnections = kMaxConnections;
        /// A file is fetched in pieces only when it is at least twice this.
        quint64 minSplitBytes = kMinSplitBytes;
        std::chrono::milliseconds rampInterval = kRampInterval;
        /// What one second of a refused segment's wait is worth (tests shorten it).
        std::chrono::milliseconds retryUnit{1'000};
    };

    static constexpr int kTransferAttempts = 3;

    explicit DownloadEngine(Options options, QObject* parent = nullptr);
    ~DownloadEngine() override;

    /// Where new downloads go from now on. The folder it replaces keeps
    /// counting as a place the app may open and delete files in. False when
    /// the folder cannot be made or written.
    [[nodiscard]] bool setDownloadRoot(const QString& root);
    [[nodiscard]] const QString& downloadRoot() const noexcept { return options_.downloadRoot; }
    /// The folders downloads may live in: the current one and the former ones.
    [[nodiscard]] QStringList approvedRoots() const;

    /// Adds a subtitle to a download that is under way (it is saved with the
    /// video) or finished (it is fetched now). Nothing for an unknown job.
    void attachSubtitle(const QString& jobId, const SubtitleRequest& subtitle);

    /// The saved subtitle of a finished download, when it has one and the file
    /// is still inside a download folder.
    [[nodiscard]] std::optional<QString> subtitleFile(const QString& jobId) const;

    /// The account's downloads, oldest first; a replaced one is not listed.
    [[nodiscard]] QList<Record> list(const QString& accountKey) const;
    [[nodiscard]] std::optional<Record> find(const QString& jobId) const;
    /// Every record held, replaced ones included (what `DownloadService` copies).
    [[nodiscard]] QList<Record> snapshot() const;

    StartOutcome start(StartRequest request, const QString& accountKey);
    /// Stops a transfer at once and keeps what has arrived.
    void pause(const QString& jobId);
    /// Queues a paused or failed download again.
    void resume(const QString& jobId);
    /// Stops it and deletes its files and sealed request.
    void remove(const QString& jobId);
    /// `remove` for a download that is not finished yet; a finished one is
    /// left alone, so a cancel confirmed after the transfer ended keeps the
    /// video.
    void cancel(const QString& jobId);
    /// Marks a finished download whose file was deleted outside the app as
    /// failed (missing file), and one whose file came back, whole, as
    /// finished again. A download folder that is away (an unplugged drive)
    /// says nothing either way.
    void reconcileFiles();

    /// The 16:9 picture a download's card shows (an episode still, else the
    /// title's backdrop), found after the download was asked for. Only an
    /// HTTPS address is kept. Once the video is whole the picture is saved
    /// beside it.
    void setLandscapeArtwork(const QString& jobId, const QString& url);
    /// Writes a picture beside a finished video, through a temporary file
    /// so a half-written one is never shown. False when the download is not
    /// finished, is being deleted, or its folder is not a download folder.
    bool saveSidecar(const QString& jobId, SidecarKind kind, const QByteArray& encoded);

    /// A finished download's file, when it is still there.
    [[nodiscard]] std::optional<QString> playableFile(const QString& jobId) const;

    /// Moves the downloads made without an account (`from`) to the account
    /// they now belong to (`to`), when someone signs in. Files and sealed
    /// requests stay where they are; only the owner changes. Where both
    /// already hold the same video, one copy stays (see `planAdoption`) and
    /// the other goes like any removed download, or is forgotten with its
    /// files kept when its drive is away.
    void adoptAccount(const QString& from, const QString& to);

    /// Only the active account's downloads run. When it changes (a sign-out,
    /// another account), the transfer of the account that left goes back to
    /// the queue, and goes on when that account is active again.
    void setActiveAccount(const QString& accountKey);

signals:
    void changed(const QString& jobId);
    void removed(const QString& jobId);
    /// A download was removed but a file of it could not be deleted (another
    /// program holds it open); the next launch tries again.
    void deletionIncomplete(const QString& jobId);

private:
    struct Transfer;

    void load();
    /// What reading the index found.
    enum class IndexRead { Missing, Held, Unreadable, Read };
    /// Reads the index at `path` into `records`, trying `attempts` times to
    /// open it. An index that opens but cannot be understood is set aside.
    IndexRead readIndex(const QString& path, QList<Record>& records, int attempts);
    /// Takes in what a run that could never save its index kept beside it:
    /// of two copies of a download, the one changed last wins. The ids it
    /// added or replaced; the side file goes once the index holds them.
    QStringList mergePendingIndex();
    /// While the index is held, adds what it lists once it can be opened, so
    /// a save adds to those downloads instead of replacing them. The ids
    /// added; nothing while it is still held.
    std::optional<QStringList> mergeHeldIndex();
    /// `mergeHeldIndex`, then settles what was added and moves the queue as
    /// at start-up. Only from the durable timer: it adds and removes records,
    /// so no engine call may be under way. False while it is still held.
    bool takeHeldIndex();
    /// Finishes what a previous run left half done among `jobIds`, already
    /// in `records_`: removals it began, and files kept for a replacement.
    void settleLeftovers(const QStringList& jobIds);
    /// Saves the index; false when it is held or cannot be written.
    bool save();
    /// Writes every record in the index's format to `path`.
    bool writeIndex(const QString& path, const QList<Record>& records) const;
    void touch(Record& record);
    void announce(const Record& record);
    [[nodiscard]] QString indexPath() const;
    /// Where a run that ends while the index is still held keeps its records.
    [[nodiscard]] QString pendingIndexPath() const;
    [[nodiscard]] QString vaultPath(const QString& jobId) const;
    [[nodiscard]] std::optional<SourceRequest> readRequest(const QString& jobId) const;
    bool writeRequest(const QString& jobId, const SourceRequest& request) const;
    /// Deletes a job's sealed request, letting the protector forget it first.
    void removeRequest(const QString& jobId) const;

    /// The download folder `rootPath` lies in, the one whose absence means
    /// a drive is away rather than a file deleted.
    [[nodiscard]] static QString presenceFolder(const QString& rootPath,
                                                const QStringList& roots);
    void pump();
    void begin(const QString& jobId);
    void send(Transfer& transfer);
    void onHeaders(Transfer& transfer);
    void onData(Transfer& transfer);
    void onFinished(Transfer& transfer);
    void fail(Transfer& transfer, Failure failure);
    void retryOrFail(Transfer& transfer, Failure failure);
    /// The next attempt, once `retryOrFail`'s wait is over.
    void tryAgain(Transfer& transfer);
    /// Publishes the byte count and the rate, at most every progress interval.
    void reportRate(Transfer& transfer);
    void complete(Transfer& transfer);
    void stopTransfer(bool keepPart);
    /// Fails a transfer whose source sent a placeholder, keeping none of it.
    void refuseStandIn(Transfer& transfer);
    /// Syncs a one-connection part to the disk, so its stored count may move up.
    void syncPart();
    /// False when a file of it is still there afterwards.
    [[nodiscard]] bool deleteFiles(const Record& record);
    /// Stops `jobId`, deletes its files and sealed request and forgets it,
    /// leaving whatever it was replacing hidden.
    void discard(const QString& jobId);
    /// Makes room for `replacementId`, which replaces `existingId`: the
    /// existing download stops and pauses; when it is itself an unfinished
    /// replacement it goes, and the download it was replacing is the one
    /// kept. Answers the id of the record kept behind the replacement.
    QString prepareReplacement(const QString& existingId);
    /// Starts fetching `transfer`'s file over several connections.
    void startSegmented(Transfer& transfer, SegmentTable table);
    void onSegmentedProgress(Transfer& transfer);
    /// Saves the chosen subtitle beside the finished video, best effort: a
    /// subtitle that cannot be had never fails the download.
    /// What happens to the sealed request once a subtitle has been tried.
    enum class SubtitleEnd { KeepRequest, ReleaseRequest };
    void fetchSubtitle(const QString& jobId, const SubtitleRequest& subtitle,
                       SubtitleEnd end = SubtitleEnd::KeepRequest);
    /// Fetches the logo and the art of every finished download that lacks
    /// them, at most once a minute each.
    void savePictures();
    void fetchPicture(const QString& jobId, SidecarKind kind, const QString& url);

    Options options_;
    QHash<QString, Record> records_;
    QNetworkAccessManager network_;
    std::unique_ptr<Transfer> active_;
    QTimer durable_;
    bool dirty_ = false;
    /// The index is there but could not be opened at launch (another
    /// program holds it): it is not saved over until it has been read, or
    /// the downloads it lists would be lost.
    bool indexHeld_ = false;
    quint64 sequence_ = 0;
    /// When each picture (`<job>|logo`, `<job>|art`) was last asked for.
    QHash<QString, qint64> picturesAsked_;
};

}  // namespace halo::core::downloads
