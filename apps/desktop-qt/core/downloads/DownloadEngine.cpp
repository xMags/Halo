#include "downloads/DownloadEngine.h"

#include "downloads/Adoption.h"
#include "downloads/Containment.h"
#include "downloads/FileSync.h"
#include "downloads/HttpAnswer.h"
#include "downloads/Naming.h"
#include "downloads/Redirect.h"
#include "downloads/SegmentTable.h"
#include "downloads/SegmentedRun.h"
#include "downloads/SpaceWatch.h"

#include "art/ArtworkUrl.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStorageInfo>
#include <QThread>

#include <algorithm>

namespace halo::core::downloads {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

Q_LOGGING_CATEGORY(lcDownloads, "halo.downloads")

constexpr int kIndexVersion = 1;
constexpr qint64 kProgressMs = 250;
constexpr qint64 kRateWindowMs = 3000;

quint64 nowMs() {
    return static_cast<quint64>(QDateTime::currentMSecsSinceEpoch());
}

QString fingerprintOf(const QString& text) {
    return QString::fromLatin1(
        QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha256).toHex());
}

bool isHttpUrl(const QString& text) {
    const QUrl url(text, QUrl::StrictMode);
    return !text.isEmpty() && text.size() <= 32'768 && !text.contains(QChar(u'\0')) &&
           url.isValid() && (url.scheme() == u"http" || url.scheme() == u"https") &&
           !url.host().isEmpty();
}

/// What a part file's table says about resuming it.
struct Restored {
    std::optional<SegmentTable> table;
    /// A table that no longer fits was found (and removed): the part's length
    /// says nothing about what arrived, so it starts over.
    bool partUntrusted = false;
};

constexpr qint64 kMaxTableBytes = 4LL * 1024 * 1024;

Restored restoreTable(const Record& record, qint64 onDisk) {
    const QString path = tablePath(record.partPath());
    QFile file(path);
    if (!file.exists()) {
        return {};
    }
    std::optional<SegmentTable> table;
    if (file.size() <= kMaxTableBytes && file.open(QIODevice::ReadOnly) && onDisk >= 0 &&
        record.validator.has_value() && record.totalBytes > 0) {
        if (const auto saved = decodeTable(file.readAll())) {
            table = SegmentTable::restore(*saved, record.totalBytes, *record.validator,
                                          static_cast<quint64>(onDisk));
        }
    }
    file.close();
    if (!table.has_value()) {
        QFile::remove(path);
        QFile::remove(tableTempPath(path));
        return {std::nullopt, true};
    }
    return {std::move(table), false};
}

void removeTable(const QString& partPath) {
    const QString path = tablePath(partPath);
    QFile::remove(path);
    QFile::remove(tableTempPath(path));
}

/// Writes the table beside a part. It must exist before the part grows to
/// full length: a full-length part with no table counts as complete.
bool writeTable(const QString& partPath, const SegmentTable& table, quint64 total,
                const QString& validator) {
    QSaveFile out(tablePath(partPath));
    if (!out.open(QIODevice::WriteOnly)) {
        return false;
    }
    out.write(encodeTable(table.saved(total, validator)));
    return out.commit();
}

/// The part's length, or the stored count when that is shorter. The count
/// is written only after the part was synced, so past it the length may
/// cover bytes a power cut lost; a count of 0 means nothing was synced yet.
quint64 trustedLength(qint64 onDisk, quint64 stored) {
    const auto length = static_cast<quint64>(std::max<qint64>(onDisk, 0));
    return std::min(stored, length);
}

/// Every byte arrived in an earlier run, which stopped before the rename (a
/// rename that failed, or a crash just before it): the file only needs its
/// name. A readable table says so itself; a part that once had a table that
/// cannot be read may be full length with holes and never counts. Without a
/// table the part's length is what arrived.
bool arrivedWhole(const Record& record, qint64 onDisk, const Restored& restored) {
    if (restored.table.has_value()) {
        return restored.table->isComplete();
    }
    return !restored.partUntrusted && record.totalBytes > 0 &&
           trustedLength(onDisk, record.downloadedBytes) == record.totalBytes;
}

/// Where a part without a table resumes: its length, unless the stored count
/// (written only after the part was synced) is shorter, since past it the
/// length may cover bytes a power cut lost.
quint64 resumeOffset(const Record& record, qint64 onDisk, const Restored& restored) {
    if (restored.table.has_value()) {
        return restored.table->received();
    }
    return !restored.partUntrusted && record.validator.has_value() && onDisk > 0
               ? trustedLength(onDisk, record.downloadedBytes)
               : 0;
}

}  // namespace

struct DownloadEngine::Transfer {
    QString jobId;
    SourceRequest source;
    QUrl url;
    bool crossOrigin = false;
    int hops = 0;
    int attempt = 1;
    quint64 offset = 0;
    QPointer<QNetworkReply> reply;
    QFile part;
    QTimer first;
    QTimer stall;
    /// The wait before the next attempt. Owned here, so a transfer that was
    /// stopped (paused, removed) can never be restarted by a wait it left.
    QTimer retry;
    /// Reports the rate while nothing arrives too: a stall or a retry wait
    /// shows the speed falling, not the last one frozen.
    QTimer tick;
    std::unique_ptr<RateWindow> rate;
    QElapsedTimer clock;
    qint64 lastProgress = 0;
    /// The byte count the last progress report carried.
    quint64 reported = 0;
    bool headersOk = false;
    bool headersSeen = false;
    /// The reply was stopped on purpose (pause, redirect, retry): its
    /// `finished` is not news.
    bool superseded = false;
    /// Several connections are fetching it; `reply` is idle.
    std::unique_ptr<SegmentedRun> run;
    /// The source ignored a range request: one connection for this transfer.
    bool noSegments = false;
    /// On one connection: the bytes known to be on the disk, not just handed
    /// to the system. Only this count is stored, so a resume after a power
    /// cut never trusts bytes that were lost with it.
    quint64 synced = 0;
    /// Looks at the volume's free space while bytes arrive on one connection.
    std::optional<SpaceWatch> space;
};

QStringList DownloadEngine::approvedRoots() const {
    QStringList roots{options_.downloadRoot};
    for (const QString& root : options_.formerRoots) {
        if (!roots.contains(root)) {
            roots.append(root);
        }
    }
    return roots;
}

bool DownloadEngine::setDownloadRoot(const QString& root) {
    if (root.isEmpty() || !QDir().mkpath(root)) {
        return false;
    }
    // A folder that cannot be written would fail every download after it.
    QFile probe(QDir(root).filePath(u".halo-write-test"_s));
    if (!probe.open(QIODevice::WriteOnly)) {
        return false;
    }
    probe.close();
    probe.remove();
    if (!samePath(root, options_.downloadRoot)) {
        if (!options_.formerRoots.contains(options_.downloadRoot)) {
            options_.formerRoots.append(options_.downloadRoot);
        }
        options_.downloadRoot = root;
    }
    return true;
}

DownloadEngine::DownloadEngine(Options options, QObject* parent)
    : QObject(parent), options_(std::move(options)) {
    QDir().mkpath(options_.dataDir);
    QDir().mkpath(options_.dataDir + u"/download-requests"_s);
    QDir().mkpath(options_.downloadRoot);
    durable_.setInterval(options_.durableMs);
    connect(&durable_, &QTimer::timeout, this, [this] {
        // A held index is taken in only here, with no engine call under way:
        // taking it in adds and settles records, which would pull them from
        // under a caller that holds one across `save()`.
        if (indexHeld_ && !takeHeldIndex()) {
            return;
        }
        syncPart();
        if (dirty_) {
            save();
        }
    });
    durable_.start();
    load();
    QTimer::singleShot(0, this, &DownloadEngine::pump);
}

DownloadEngine::~DownloadEngine() {
    // Subtitle and picture requests still in flight answer to nothing from
    // here on: the network manager is a member, so it tears its replies down
    // while this engine is half destroyed.
    for (QNetworkReply* reply : network_.findChildren<QNetworkReply*>()) {
        reply->disconnect(this);
    }
    stopTransfer(true);
    // What the file holds is kept with what this run did; the next start
    // settles it.
    if (indexHeld_) {
        static_cast<void>(mergeHeldIndex());
    }
    if (indexHeld_) {
        // Held for the whole run: what it did goes beside the index, or its
        // downloads (files, sealed requests) would belong to no record.
        QList<Record> kept = records_.values();
        QList<Record> earlier;
        if (readIndex(pendingIndexPath(), earlier, 1) == IndexRead::Read) {
            for (const Record& record : std::as_const(earlier)) {
                if (!records_.contains(record.jobId)) {
                    kept.append(record);
                }
            }
        }
        if (!writeIndex(pendingIndexPath(), kept)) {
            qCWarning(lcDownloads) << "the downloads of this run could not be kept";
        }
        return;
    }
    save();
}

QString DownloadEngine::indexPath() const {
    return options_.dataDir + u"/downloads-index.json"_s;
}

QString DownloadEngine::pendingIndexPath() const {
    return options_.dataDir + u"/downloads-index.pending.json"_s;
}

QString DownloadEngine::vaultPath(const QString& jobId) const {
    return options_.dataDir + u"/download-requests/"_s + jobId + u".bin"_s;
}

std::optional<SourceRequest> DownloadEngine::readRequest(const QString& jobId) const {
    QFile file(vaultPath(jobId));
    if (options_.protector == nullptr || !file.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    const auto plain = options_.protector->unprotect(file.readAll());
    return plain ? SourceRequest::fromJson(*plain) : std::nullopt;
}

void DownloadEngine::removeRequest(const QString& jobId) const {
    if (options_.protector != nullptr) {
        if (QFile file(vaultPath(jobId)); file.open(QIODevice::ReadOnly)) {
            options_.protector->forget(file.readAll());
        }
    }
    QFile::remove(vaultPath(jobId));
}

bool DownloadEngine::writeRequest(const QString& jobId, const SourceRequest& request) const {
    if (options_.protector == nullptr) {
        return false;
    }
    const auto sealed = options_.protector->protect(request.toJson());
    if (!sealed) {
        return false;
    }
    // A request sealed earlier for this job is replaced: the protector lets
    // its secret go.
    if (QFile previous(vaultPath(jobId)); previous.open(QIODevice::ReadOnly)) {
        options_.protector->forget(previous.readAll());
    }
    QSaveFile file(vaultPath(jobId));
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    file.write(*sealed);
    return file.commit();
}

DownloadEngine::IndexRead DownloadEngine::readIndex(const QString& path, QList<Record>& records,
                                                    int attempts) {
    constexpr int kOpenRetryMs = 100;
    QFile file(path);
    if (!file.exists()) {
        return IndexRead::Missing;
    }
    // Another program (a backup or sync tool, a scanner) may hold the file
    // for a moment. That is not damage: it is waited for, and never replaced.
    bool opened = file.open(QIODevice::ReadOnly);
    for (int attempt = 1; !opened && attempt < attempts; ++attempt) {
        QThread::msleep(kOpenRetryMs);
        opened = file.open(QIODevice::ReadOnly);
    }
    if (!opened) {
        return IndexRead::Held;
    }
    const QJsonObject index = QJsonDocument::fromJson(file.readAll()).object();
    file.close();
    if (index.value(u"version"_s).toInt() != kIndexVersion) {
        qCWarning(lcDownloads) << "the download index is unreadable or of another version";
        // Set aside, not overwritten by the empty list that starts in its place.
        const QString aside = path + u".unreadable"_s;
        QFile::remove(aside);
        QFile::rename(path, aside);
        return IndexRead::Unreadable;
    }
    for (const QJsonValue& value : index.value(u"entries"_s).toArray()) {
        std::optional<Record> record = Record::fromJson(value.toObject());
        if (!record || !isSafeFileName(record->fileName) ||
            !QDir::isAbsolutePath(record->rootPath)) {
            continue;
        }
        // A transfer that was under way is queued again, unless it was paused on purpose.
        if (record->status == Status::Downloading) {
            record->status = record->explicitPause ? Status::Paused : Status::Queued;
        }
        records.append(*record);
    }
    return IndexRead::Read;
}

std::optional<QStringList> DownloadEngine::mergeHeldIndex() {
    QList<Record> found;
    const IndexRead read = readIndex(indexPath(), found, 1);
    if (read == IndexRead::Held) {
        return std::nullopt;
    }
    indexHeld_ = false;
    // What this run did wins over what the file says about the same job.
    QStringList taken;
    for (const Record& record : std::as_const(found)) {
        if (!records_.contains(record.jobId)) {
            records_.insert(record.jobId, record);
            taken.append(record.jobId);
        }
    }
    for (const QString& jobId : mergePendingIndex()) {
        if (!taken.contains(jobId)) {
            taken.append(jobId);
        }
    }
    qCInfo(lcDownloads) << "the download index could be read again;" << taken.size()
                        << "downloads taken in";
    return taken;
}

QStringList DownloadEngine::mergePendingIndex() {
    QList<Record> pending;
    if (readIndex(pendingIndexPath(), pending, 1) != IndexRead::Read) {
        return {};
    }
    QStringList taken;
    for (const Record& record : std::as_const(pending)) {
        const auto known = records_.constFind(record.jobId);
        if (known == records_.constEnd() || known->updatedAt < record.updatedAt) {
            records_.insert(record.jobId, record);
            taken.append(record.jobId);
        }
    }
    // Gone only once the index itself lists them.
    if (save()) {
        QFile::remove(pendingIndexPath());
    }
    return taken;
}

bool DownloadEngine::takeHeldIndex() {
    const std::optional<QStringList> taken = mergeHeldIndex();
    if (!taken.has_value()) {
        return false;
    }
    for (const QString& jobId : *taken) {
        announce(records_.value(jobId));
    }
    // Taken in late, they are settled as at start-up, and the queue moves.
    settleLeftovers(*taken);
    QTimer::singleShot(0, this, &DownloadEngine::pump);
    return true;
}

void DownloadEngine::load() {
    constexpr int kOpenAttempts = 5;
    QList<Record> found;
    const IndexRead read = readIndex(indexPath(), found, kOpenAttempts);
    if (read == IndexRead::Held) {
        qCWarning(lcDownloads) << "the download index cannot be opened; it is read again "
                                  "before anything is saved over it";
        indexHeld_ = true;
        return;
    }
    QStringList loaded;
    for (const Record& record : std::as_const(found)) {
        records_.insert(record.jobId, record);
        loaded.append(record.jobId);
    }
    for (const QString& jobId : mergePendingIndex()) {
        if (!loaded.contains(jobId)) {
            loaded.append(jobId);
        }
    }
    if (loaded.isEmpty()) {
        return;
    }
    settleLeftovers(loaded);
    reconcileFiles();
    // A finished download whose subtitle was not tried before the app
    // closed still has its sealed request: the subtitle is tried now.
    for (const QString& jobId : std::as_const(loaded)) {
        const auto record = records_.constFind(jobId);
        if (record == records_.constEnd() || record->status != Status::Done ||
            !QFileInfo::exists(vaultPath(jobId))) {
            continue;
        }
        const std::optional<SourceRequest> request = readRequest(jobId);
        if (request.has_value() && request->subtitle.has_value() &&
            isHttpUrl(request->subtitle->url) && !record->subtitleFileName.has_value()) {
            fetchSubtitle(jobId, *request->subtitle, SubtitleEnd::ReleaseRequest);
        } else {
            removeRequest(jobId);
        }
    }
}

void DownloadEngine::setLandscapeArtwork(const QString& jobId, const QString& url) {
    const auto found = records_.find(jobId);
    if (found == records_.end() || found->pendingDeletion || !isSidecarSourceUrl(url) ||
        found->media.landscapeArtwork == url) {
        return;
    }
    found->media.landscapeArtwork = url;
    touch(*found);
    save();
    announce(*found);
    savePictures();
}

void DownloadEngine::savePictures() {
    if (options_.pictures == nullptr) {
        return;
    }
    constexpr qint64 kAskAgainMs = 60'000;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (const Record& record : std::as_const(records_)) {
        if (record.status != Status::Done || record.pendingDeletion) {
            continue;
        }
        for (const SidecarKind kind : {SidecarKind::Logo, SidecarKind::Art}) {
            // The logo by the title's IMDb id; the art at the width a card draws.
            const QString url =
                kind == SidecarKind::Logo
                    ? core::metahubLogoUrl(record.media.metaId.value_or(QString()))
                    : core::cardArtworkUrl(record.media.landscapeArtwork.value_or(QString()),
                                           1280);
            if (!isSidecarSourceUrl(url)) {
                continue;
            }
            const QString key = record.jobId + (kind == SidecarKind::Logo ? u"|logo"_s : u"|art"_s);
            const auto asked = picturesAsked_.constFind(key);
            if (asked != picturesAsked_.constEnd() && now - *asked < kAskAgainMs) {
                continue;
            }
            picturesAsked_.insert(key, now);
            if (QFileInfo::exists(sidecarPath(record.target(), kind))) {
                continue;
            }
            fetchPicture(record.jobId, kind, url);
        }
    }
}

void DownloadEngine::fetchPicture(const QString& jobId, SidecarKind kind, const QString& url) {
    constexpr qint64 kMaximumPictureBytes = 10LL * 1024 * 1024;
    QNetworkRequest request{QUrl(url)};
    request.setTransferTimeout(20'000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    QNetworkReply* const reply = network_.get(request);
    // Stopped as soon as it is known to be too large, not once it is all in.
    connect(reply, &QNetworkReply::downloadProgress, this, [reply](qint64 received, qint64 total) {
        if (received > kMaximumPictureBytes || total > kMaximumPictureBytes) {
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, jobId, kind] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            // Offline or no such picture: asked again a minute later at the soonest.
            return;
        }
        const QByteArray body = reply->read(kMaximumPictureBytes + 1);
        if (body.isEmpty() || body.size() > kMaximumPictureBytes) {
            return;
        }
        const std::optional<QByteArray> encoded = options_.pictures->reencode(body, kind);
        if (encoded.has_value()) {
            static_cast<void>(saveSidecar(jobId, kind, *encoded));
        }
    });
}

bool DownloadEngine::saveSidecar(const QString& jobId, SidecarKind kind,
                                 const QByteArray& encoded) {
    constexpr qsizetype kMaximumSidecarBytes = 10LL * 1024 * 1024;
    const auto found = records_.constFind(jobId);
    if (found == records_.constEnd() || found->status != Status::Done || found->pendingDeletion ||
        encoded.isEmpty() || encoded.size() > kMaximumSidecarBytes) {
        return false;
    }
    const QString target = sidecarPath(found->target(), kind);
    if (!QFileInfo(found->rootPath).isDir() ||
        !isContained(target, resolveRoots(approvedRoots()))) {
        return false;
    }
    QSaveFile file(target);
    if (!file.open(QIODevice::WriteOnly) || file.write(encoded) != encoded.size() ||
        !file.commit()) {
        return false;
    }
    // The card reads the picture from now on.
    announce(*found);
    return true;
}

void DownloadEngine::settleLeftovers(const QStringList& jobIds) {
    QStringList finishing;
    for (const QString& jobId : jobIds) {
        if (records_.value(jobId).pendingDeletion) {
            finishing.append(jobId);
        }
    }
    for (const QString& jobId : finishing) {
        // A removal a previous run began but did not finish.
        remove(jobId);
    }
    // A kept file whose replacement is gone comes back; one whose replacement
    // finished before the old file was deleted is deleted now.
    QStringList settled;
    for (const QString& jobId : jobIds) {
        const auto record = records_.find(jobId);
        if (record == records_.end() || record->replacedBy.isEmpty()) {
            continue;
        }
        const auto replacement = records_.constFind(record->replacedBy);
        if (replacement == records_.constEnd()) {
            record->replacedBy.clear();
        } else if (replacement->status == Status::Done) {
            settled.append(jobId);
        }
    }
    for (const QString& jobId : settled) {
        remove(jobId);
    }
}

bool DownloadEngine::save() {
    // Never saved over an index that has not been read: the durable timer
    // takes it in once it can, and saves then.
    if (indexHeld_) {
        dirty_ = true;
        return false;
    }
    dirty_ = false;
    return writeIndex(indexPath(), records_.values());
}

bool DownloadEngine::writeIndex(const QString& path, const QList<Record>& records) const {
    QJsonArray entries;
    QList<Record> sorted = records;
    std::ranges::sort(sorted, [](const Record& a, const Record& b) {
        return a.createdAt != b.createdAt ? a.createdAt < b.createdAt : a.jobId < b.jobId;
    });
    for (const Record& record : sorted) {
        // A transfer on one connection stores only what was synced.
        if (active_ && active_->jobId == record.jobId && !active_->run &&
            active_->synced < record.downloadedBytes) {
            Record stored = record;
            stored.downloadedBytes = active_->synced;
            entries.append(stored.toJson());
            continue;
        }
        entries.append(record.toJson());
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        qCWarning(lcDownloads) << "the download index cannot be written:" << file.errorString();
        return false;
    }
    file.write(QJsonDocument(QJsonObject{{u"version"_s, kIndexVersion}, {u"entries"_s, entries}})
                   .toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        qCWarning(lcDownloads) << "the download index cannot be saved:" << file.errorString();
        return false;
    }
    return true;
}

void DownloadEngine::touch(Record& record) {
    record.updatedAt = nowMs();
    dirty_ = true;
}

void DownloadEngine::announce(const Record& record) {
    emit changed(record.jobId);
}

QList<Record> DownloadEngine::list(const QString& accountKey) const {
    QList<Record> list;
    for (const Record& record : records_) {
        if (record.accountKey == accountKey && !record.pendingDeletion &&
            record.replacedBy.isEmpty()) {
            list.append(record);
        }
    }
    std::ranges::sort(list, [](const Record& a, const Record& b) {
        return a.createdAt != b.createdAt ? a.createdAt < b.createdAt : a.jobId < b.jobId;
    });
    return list;
}

QList<Record> DownloadEngine::snapshot() const {
    return records_.values();
}

std::optional<Record> DownloadEngine::find(const QString& jobId) const {
    const auto found = records_.constFind(jobId);
    return found == records_.constEnd() ? std::nullopt : std::optional(*found);
}

std::optional<QString> DownloadEngine::playableFile(const QString& jobId) const {
    const auto found = records_.constFind(jobId);
    if (found == records_.constEnd() || found->status != Status::Done) {
        return std::nullopt;
    }
    const QString target = found->target();
    const QStringList roots = resolveRoots(approvedRoots());
    if (!QFileInfo::exists(target) || !isContained(target, roots)) {
        return std::nullopt;
    }
    return target;
}

StartOutcome DownloadEngine::start(StartRequest request, const QString& accountKey) {
    if (accountKey.isEmpty()) {
        return StartError{tr("Sign in before downloading.")};
    }
    const Media& media = request.media;
    if (media.videoId.isEmpty() || media.videoId.size() > 1024 || media.itemId.isEmpty() ||
        media.itemId.size() > 1024 || media.title.isEmpty()) {
        return StartError{tr("Complete media metadata is required for a download.")};
    }
    if (!isHttpUrl(request.source.url)) {
        return StartError{tr("Choose a valid HTTP(S) source.")};
    }
    // Only a picture address that may be fetched is kept.
    if (!isSidecarSourceUrl(request.media.landscapeArtwork.value_or(QString()))) {
        request.media.landscapeArtwork.reset();
    }
    const QString fingerprint = fingerprintOf(request.source.url);
    // A finished copy deleted outside the app is not "already saved".
    reconcileFiles();

    std::optional<Record> existing;
    QString replacing;
    for (const Record& record : records_) {
        if (record.accountKey == accountKey && record.media.videoId == media.videoId &&
            !record.pendingDeletion && record.replacedBy.isEmpty()) {
            existing = record;
        }
    }
    if (existing.has_value()) {
        if (existing->sourceFingerprint == fingerprint && existing->status != Status::Failed) {
            return AlreadyExists{*existing};
        }
        const bool needsNewSource =
            existing->failure.has_value() && requiresNewSource(*existing->failure);
        if (!request.replaceExisting &&
            (existing->sourceFingerprint != fingerprint || needsNewSource)) {
            return ReplacementRequired{};
        }
        if (!request.replaceExisting) {
            // The same source failed for a reason a retry can fix.
            resume(existing->jobId);
            return Started{records_.value(existing->jobId)};
        }
        // The old file stays, out of the list, until the new one is done.
        replacing = existing->jobId;
    }

    if (!QDir().mkpath(options_.downloadRoot)) {
        return StartError{tr("The download folder is not available.")};
    }
    if (media.videoSize.has_value()) {
        const QStorageInfo storage(options_.downloadRoot);
        if (storage.isValid() && static_cast<quint64>(storage.bytesAvailable()) <
                                     *media.videoSize + options_.spaceReserve) {
            return StartError{tr("There is not enough free space for this video.")};
        }
    }

    // Each title gets its own folder, which holds its video (one per show for episodes).
    const QString title = media.showName.has_value() && !media.showName->trimmed().isEmpty()
                              ? *media.showName
                              : media.title;
    const QString folder = options_.downloadRoot + u'/' + downloadFolderName(title);
    if (!QDir().mkpath(folder) || !isWithinApprovedRoot(folder, {options_.downloadRoot})) {
        return StartError{tr("A folder for this title could not be made in the download folder.")};
    }
    QString fileName;
    for (int attempt = 1; attempt <= 99; ++attempt) {
        const QString name = downloadFileName(media.filename.value_or(QString()), media.videoId,
                                              fingerprint, accountKey, attempt);
        if (!isSafeFileName(name)) {
            break;
        }
        const QString target = folder + u'/' + name;
        bool taken = QFileInfo::exists(target) || QFileInfo::exists(target + u".part"_s);
        for (const Record& record : records_) {
            taken = taken || samePath(record.target(), target);
        }
        if (!taken) {
            fileName = name;
            break;
        }
    }
    if (fileName.isEmpty()) {
        // Nothing was saved here: the folder made for it goes again.
        if (QDir(folder).isEmpty()) {
            QDir().rmdir(folder);
        }
        return StartError{tr("A safe download filename could not be created.")};
    }

    Record record;
    record.jobId =
        QString::fromLatin1(QCryptographicHash::hash((QString::number(nowMs()) + u':' +
                                                      QString::number(sequence_++) + fingerprint)
                                                         .toUtf8(),
                                                     QCryptographicHash::Sha256)
                                .toHex())
            .left(32);
    if (!writeRequest(record.jobId, request.source)) {
        return StartError{tr("The download request could not be kept safely on this device.")};
    }
    record.accountKey = accountKey;
    record.media = request.media;
    record.fileName = fileName;
    record.rootPath = folder;
    record.sourceFingerprint = fingerprint;
    record.createdAt = nowMs();
    record.updatedAt = record.createdAt;
    records_.insert(record.jobId, record);
    if (!replacing.isEmpty()) {
        replacing = prepareReplacement(replacing);
        Record& old = records_[replacing];
        old.replacedBy = record.jobId;
        touch(old);
    }
    save();
    if (!replacing.isEmpty()) {
        announce(records_.value(replacing));
    }
    announce(record);
    QTimer::singleShot(0, this, &DownloadEngine::pump);
    return Started{record};
}

void DownloadEngine::pause(const QString& jobId) {
    const auto found = records_.find(jobId);
    if (found == records_.end() ||
        (found->status != Status::Queued && found->status != Status::Downloading)) {
        return;
    }
    if (active_ && active_->jobId == jobId) {
        stopTransfer(true);
    }
    found->status = Status::Paused;
    found->explicitPause = true;
    found->bytesPerSecond = 0;
    touch(*found);
    save();
    announce(*found);
    QTimer::singleShot(0, this, &DownloadEngine::pump);
}

void DownloadEngine::resume(const QString& jobId) {
    const auto found = records_.find(jobId);
    if (found == records_.end() ||
        (found->status != Status::Paused && found->status != Status::Failed)) {
        return;
    }
    if (found->failure.has_value() && requiresNewSource(*found->failure)) {
        return;
    }
    found->status = Status::Queued;
    found->explicitPause = false;
    found->failure.reset();
    touch(*found);
    save();
    announce(*found);
    QTimer::singleShot(0, this, &DownloadEngine::pump);
}

bool DownloadEngine::deleteFiles(const Record& record) {
    // Only inside the download folder, and never through a link.
    const QStringList roots = resolveRoots(approvedRoots());
    QStringList files{record.target(), record.partPath(), tablePath(record.partPath()),
                      tableTempPath(tablePath(record.partPath())),
                      posterSidecarPath(record.target()),
                      sidecarPath(record.target(), SidecarKind::Logo),
                      sidecarPath(record.target(), SidecarKind::Art)};
    if (record.subtitleFileName.has_value()) {
        files.append(QDir(record.rootPath).filePath(*record.subtitleFileName));
    }
    bool deletedAll = true;
    for (const QString& path : files) {
        if (QFileInfo::exists(path) && isContained(path, roots) && !QFile::remove(path) &&
            QFileInfo::exists(path)) {
            deletedAll = false;
        }
    }
    // The title's folder goes with its last file.
    QDir folder(record.rootPath);
    const QStringList approved = approvedRoots();
    const bool isRootItself = std::ranges::any_of(
        approved, [&record](const QString& root) { return samePath(record.rootPath, root); });
    if (isContained(record.rootPath, roots) && folder.isEmpty() && !isRootItself) {
        QDir().rmdir(record.rootPath);
    }
    return deletedAll;
}

void DownloadEngine::discard(const QString& jobId) {
    const auto found = records_.find(jobId);
    if (found == records_.end()) {
        return;
    }
    if (active_ && active_->jobId == jobId) {
        stopTransfer(false);
    }
    // Tombstoned first, so a crash in the middle finishes the removal at the next launch.
    found->pendingDeletion = true;
    save();
    const Record record = *found;
    const bool deleted = deleteFiles(record);
    removeRequest(jobId);
    if (!deleted) {
        // A file another program holds open stays, and so does the
        // tombstone: hidden from the list, it is deleted at the next launch.
        qCWarning(lcDownloads) << "a download's files could not all be deleted; kept for later";
        emit deletionIncomplete(jobId);
        return;
    }
    records_.remove(jobId);
}

QString DownloadEngine::prepareReplacement(const QString& existingId) {
    for (const Record& other : records_) {
        if (other.replacedBy == existingId) {
            // `existingId` is itself an unfinished replacement. The download
            // it was replacing is the one worth keeping; the unfinished one
            // goes, so one video never ends with two finished copies.
            const QString kept = other.jobId;
            discard(existingId);
            emit removed(existingId);
            return kept;
        }
    }
    if (active_ && active_->jobId == existingId) {
        stopTransfer(true);
    }
    Record& existing = records_[existingId];
    // Hidden behind its replacement, it must not hold the transfer slot.
    if (existing.status == Status::Queued || existing.status == Status::Downloading) {
        existing.status = Status::Paused;
        existing.explicitPause = true;
        existing.bytesPerSecond = 0;
    }
    return existingId;
}

void DownloadEngine::remove(const QString& jobId) {
    if (!records_.contains(jobId)) {
        return;
    }
    discard(jobId);
    // What this download was replacing is wanted again.
    QStringList restored;
    for (Record& other : records_) {
        if (other.replacedBy == jobId) {
            other.replacedBy.clear();
            touch(other);
            restored.append(other.jobId);
        }
    }
    save();
    emit removed(jobId);
    for (const QString& id : restored) {
        announce(records_.value(id));
    }
    QTimer::singleShot(0, this, &DownloadEngine::pump);
}

void DownloadEngine::cancel(const QString& jobId) {
    const auto found = records_.constFind(jobId);
    if (found == records_.constEnd() || found->status == Status::Done) {
        return;
    }
    remove(jobId);
}

QString DownloadEngine::presenceFolder(const QString& rootPath, const QStringList& roots) {
    // The download folder a record lives in: an unplugged or sleeping drive
    // takes the whole folder away, not one file.
    for (const QString& root : roots) {
        if (rootPath == root || rootPath.startsWith(root + u'/')) {
            return root;
        }
    }
    return rootPath;
}

void DownloadEngine::reconcileFiles() {
    const QStringList roots = approvedRoots();
    QList<QString> changedIds;
    for (Record& record : records_) {
        if (record.pendingDeletion) {
            continue;
        }
        const bool markedMissing =
            record.status == Status::Failed && record.failure == Failure::MissingFile;
        if (record.status != Status::Done && !markedMissing) {
            continue;
        }
        const QFileInfo file(record.target());
        const bool present = file.isFile();
        if (!present && !QFileInfo(presenceFolder(record.rootPath, roots)).isDir()) {
            continue;
        }
        if (!markedMissing && !present) {
            record.status = Status::Failed;
            record.failure = Failure::MissingFile;
            record.bytesPerSecond = 0;
        } else if (markedMissing && present &&
                   static_cast<quint64>(file.size()) == record.totalBytes) {
            record.status = Status::Done;
            record.failure.reset();
        } else {
            continue;
        }
        touch(record);
        changedIds.append(record.jobId);
    }
    // A picture that could not be had earlier (offline) is asked for again.
    savePictures();
    if (changedIds.isEmpty()) {
        return;
    }
    save();
    for (const QString& jobId : std::as_const(changedIds)) {
        announce(records_.value(jobId));
    }
}

void DownloadEngine::adoptAccount(const QString& from, const QString& to) {
    if (from.isEmpty() || to.isEmpty() || from == to) {
        return;
    }
    // What the disk says about the records on either side, read before the
    // plan: which folders are away, and which finished files are there.
    const QStringList roots = approvedRoots();
    QSet<QString> unreachable;
    QSet<QString> playable;
    for (const Record& record : std::as_const(records_)) {
        if (record.accountKey != from && record.accountKey != to) {
            continue;
        }
        if (!QFileInfo::exists(presenceFolder(record.rootPath, roots))) {
            unreachable.insert(record.jobId);
        } else if (record.status == Status::Done && playableFile(record.jobId).has_value()) {
            playable.insert(record.jobId);
        }
    }
    const AdoptionPlan plan = planAdoption(records_.values(), from, to, unreachable, playable);
    for (const QString& jobId : plan.rekey) {
        Record& record = records_[jobId];
        record.accountKey = to;
        touch(record);
    }
    // Forgotten records are stopped before they go, and their files stay.
    for (const QString& jobId : plan.forget) {
        if (active_ && active_->jobId == jobId) {
            stopTransfer(true);
        }
        records_.remove(jobId);
        removeRequest(jobId);
    }
    for (const QString& jobId : plan.discard) {
        discard(jobId);
    }
    save();
    for (const QString& jobId : plan.forget + plan.discard) {
        emit removed(jobId);
    }
    for (const QString& jobId : plan.rekey) {
        announce(records_.value(jobId));
    }
    QTimer::singleShot(0, this, &DownloadEngine::pump);
}

void DownloadEngine::setActiveAccount(const QString& accountKey) {
    if (accountKey == options_.account) {
        return;
    }
    options_.account = accountKey;
    if (active_ && records_.value(active_->jobId).accountKey != accountKey) {
        const QString jobId = active_->jobId;
        stopTransfer(true);
        Record& record = records_[jobId];
        // Waiting for its account, not paused by anyone.
        if (record.status == Status::Downloading) {
            record.status = Status::Queued;
        }
        record.bytesPerSecond = 0;
        touch(record);
        save();
        announce(record);
    }
    QTimer::singleShot(0, this, &DownloadEngine::pump);
}

void DownloadEngine::pump() {
    if (active_ || options_.account.isEmpty()) {
        return;
    }
    const Record* next = nullptr;
    for (const Record& record : records_) {
        // A download hidden behind its replacement never starts, nor does
        // one of an account that is not signed in.
        if (record.status == Status::Queued && !record.explicitPause && !record.pendingDeletion &&
            record.replacedBy.isEmpty() && record.accountKey == options_.account &&
            (next == nullptr || record.createdAt < next->createdAt ||
             (record.createdAt == next->createdAt && record.jobId < next->jobId))) {
            next = &record;
        }
    }
    if (next != nullptr) {
        begin(next->jobId);
    }
}

void DownloadEngine::begin(const QString& jobId) {
    Record& record = records_[jobId];
    const auto request = readRequest(jobId);
    if (!request) {
        record.status = Status::Failed;
        record.failure = Failure::ProtectedRequestCorrupt;
        touch(record);
        save();
        announce(record);
        QTimer::singleShot(0, this, &DownloadEngine::pump);
        return;
    }
    active_ = std::make_unique<Transfer>();
    Transfer& transfer = *active_;
    transfer.jobId = jobId;
    transfer.source = *request;
    transfer.url = QUrl(request->url);
    transfer.part.setFileName(record.partPath());
    transfer.first.setSingleShot(true);
    transfer.stall.setSingleShot(true);
    connect(&transfer.first, &QTimer::timeout, this, [this] {
        if (active_) {
            retryOrFail(*active_, Failure::Network);
        }
    });
    connect(&transfer.stall, &QTimer::timeout, this, [this] {
        if (active_) {
            retryOrFail(*active_, Failure::Network);
        }
    });
    transfer.retry.setSingleShot(true);
    connect(&transfer.retry, &QTimer::timeout, this, [this] {
        if (active_) {
            tryAgain(*active_);
        }
    });
    transfer.tick.setInterval(static_cast<int>(kProgressMs));
    connect(&transfer.tick, &QTimer::timeout, this, [this] {
        if (active_) {
            reportRate(*active_);
        }
    });
    // Resume what is on disk only when the source gave a validator for it. A
    // table beside the part says which pieces arrived; without one the part's
    // length is what arrived.
    const qint64 onDisk = QFileInfo(record.partPath()).size();
    Restored restored = restoreTable(record, onDisk);
    if (arrivedWhole(record, onDisk, restored)) {
        record.downloadedBytes = record.totalBytes;
        complete(transfer);
        return;
    }
    transfer.offset = resumeOffset(record, onDisk, restored);
    const bool keepsPart = restored.table.has_value() || transfer.offset > 0;
    if (!transfer.part.open(keepsPart ? QIODevice::ReadWrite
                                      : QIODevice::WriteOnly | QIODevice::Truncate)) {
        fail(transfer, Failure::Unknown);
        return;
    }
    // Past the trusted count the part is cut back, so its length never
    // vouches for bytes that may not be there.
    if (!restored.table.has_value() && transfer.offset < static_cast<quint64>(onDisk)) {
        transfer.part.resize(static_cast<qint64>(transfer.offset));
    }
    transfer.part.seek(static_cast<qint64>(transfer.offset));
    transfer.synced = transfer.offset;
    transfer.space.emplace(record.rootPath, options_.spaceReserve, kProgressMs);
    record.status = Status::Downloading;
    record.explicitPause = false;
    record.failure.reset();
    record.downloadedBytes = transfer.offset;
    record.bytesPerSecond = 0;
    touch(record);
    save();
    announce(record);
    transfer.clock.start();
    transfer.rate = std::make_unique<RateWindow>(kRateWindowMs, 0, transfer.offset);
    transfer.tick.start();
    if (restored.table.has_value()) {
        startSegmented(transfer, std::move(*restored.table));
        return;
    }
    send(transfer);
}

void DownloadEngine::startSegmented(Transfer& transfer, SegmentTable table) {
    const Record& record = records_[transfer.jobId];
    SegmentedConfig config;
    config.url = transfer.url;
    config.validator = record.validator.value_or(QString());
    config.total = record.totalBytes;
    config.partPath = record.partPath();
    config.stallMs = options_.stallMs;
    config.maxConnections = options_.maxConnections;
    config.minSplitBytes = options_.minSplitBytes;
    config.rampInterval = options_.rampInterval;
    config.retryUnit = options_.retryUnit;
    config.spaceReserve = options_.spaceReserve;
    config.spaceCheckMs = static_cast<int>(kProgressMs);
    config.preallocated = isPreallocated(transfer.part);
    // The source's headers stop at the first hop that left its origin.
    if (!transfer.crossOrigin) {
        for (auto it = transfer.source.headers.cbegin(); it != transfer.source.headers.cend();
             ++it) {
            config.headers.append({it.key().toLatin1(), it.value().toLatin1()});
        }
    }
    transfer.first.stop();
    transfer.stall.stop();
    transfer.run =
        std::make_unique<SegmentedRun>(transfer.part, std::move(table), std::move(config));
    SegmentedRun* const run = transfer.run.get();
    // Queued, so a handler may end the run that called it.
    connect(
        run, &SegmentedRun::progress, this,
        [this, run] {
            if (active_ && active_->run.get() == run) {
                onSegmentedProgress(*active_);
            }
        },
        Qt::QueuedConnection);
    connect(
        run, &SegmentedRun::completed, this,
        [this, run] {
            if (!active_ || active_->run.get() != run) {
                return;
            }
            Record& record = records_[active_->jobId];
            record.downloadedBytes = record.totalBytes;
            complete(*active_);
        },
        Qt::QueuedConnection);
    connect(
        run, &SegmentedRun::failed, this,
        [this, run](Failure failure) {
            if (!active_ || active_->run.get() != run) {
                return;
            }
            if (requiresNewSource(failure)) {
                fail(*active_, failure);
            } else {
                retryOrFail(*active_, failure);
            }
        },
        Qt::QueuedConnection);
    connect(
        run, &SegmentedRun::rangesUnsupported, this,
        [this, run] {
            if (!active_ || active_->run.get() != run) {
                return;
            }
            Transfer& transfer = *active_;
            Record& record = records_[transfer.jobId];
            // What arrived can be kept only when it is the start of the file.
            const quint64 keep = run->contiguousBytes().value_or(0);
            transfer.run.reset();
            transfer.noSegments = true;
            // The part shrinks before its table goes: a full-length part
            // with no table counts as complete, so it may never be left
            // that way, by a failed shrink or by the app ending between the
            // two steps.
            if (!transfer.part.resize(static_cast<qint64>(keep)) ||
                !transfer.part.seek(static_cast<qint64>(keep))) {
                fail(transfer, Failure::Unknown);
                return;
            }
            removeTable(record.partPath());
            transfer.offset = keep;
            record.downloadedBytes = keep;
            transfer.synced = syncFile(transfer.part) ? keep : 0;
            transfer.rate->reset(transfer.clock.elapsed(), keep);
            send(transfer);
        },
        Qt::QueuedConnection);
    run->start();
    // Without its table a later run could not tell what arrived.
    if (!QFile::exists(tablePath(record.partPath()))) {
        transfer.run->stop();
        transfer.run.reset();
        fail(transfer, Failure::Unknown);
    }
}

void DownloadEngine::onSegmentedProgress(Transfer& transfer) {
    Record& record = records_[transfer.jobId];
    record.downloadedBytes = transfer.run->received();
    reportRate(transfer);
}

void DownloadEngine::reportRate(Transfer& transfer) {
    Record& record = records_[transfer.jobId];
    const qint64 now = transfer.clock.elapsed();
    if (now - transfer.lastProgress < kProgressMs) {
        return;
    }
    transfer.lastProgress = now;
    const quint64 rate = transfer.rate->record(now, record.downloadedBytes);
    const bool moved = record.downloadedBytes != transfer.reported;
    if (!moved && rate == record.bytesPerSecond) {
        return;
    }
    transfer.reported = record.downloadedBytes;
    record.bytesPerSecond = rate;
    if (moved) {
        touch(record);
    }
    announce(record);
}

void DownloadEngine::send(Transfer& transfer) {
    const Record& record = records_[transfer.jobId];
    QNetworkRequest request(transfer.url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::AutoDeleteReplyOnFinishAttribute, false);
    // Bytes exactly as stored: no transfer compression to mix into a ranged answer.
    request.setRawHeader("Accept-Encoding", "identity");
    if (!transfer.crossOrigin) {
        for (auto it = transfer.source.headers.cbegin(); it != transfer.source.headers.cend();
             ++it) {
            if (!ownedByTransfer(it.key().toLatin1())) {
                request.setRawHeader(it.key().toLatin1(), it.value().toLatin1());
            }
        }
    }
    if (transfer.offset > 0) {
        request.setRawHeader("Range", "bytes=" + QByteArray::number(transfer.offset) + "-");
        if (record.validator.has_value()) {
            request.setRawHeader("If-Range", record.validator->toLatin1());
        }
    }
    transfer.headersSeen = false;
    transfer.headersOk = false;
    transfer.superseded = false;
    QNetworkReply* const reply = network_.get(request);
    transfer.reply = reply;
    transfer.first.start(options_.firstResponseMs);
    connect(reply, &QNetworkReply::metaDataChanged, this, [this, reply] {
        if (active_ && active_->reply == reply && !active_->headersSeen) {
            onHeaders(*active_);
        }
    });
    connect(reply, &QNetworkReply::readyRead, this, [this, reply] {
        if (active_ && active_->reply == reply) {
            onData(*active_);
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        const bool current = active_ && active_->reply == reply;
        if (current && !active_->superseded) {
            onFinished(*active_);
        }
        reply->deleteLater();
    });
}

void DownloadEngine::onHeaders(Transfer& transfer) {
    QNetworkReply* const reply = transfer.reply;
    const QVariant statusValue = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
    if (!statusValue.isValid()) {
        return;
    }
    transfer.headersSeen = true;
    transfer.first.stop();
    Record& record = records_[transfer.jobId];
    const int status = statusValue.toInt();

    if (isRedirectStatus(status)) {
        const auto target = nextRedirectTarget(
            transfer.url, QString::fromUtf8(reply->rawHeader("Location")), transfer.hops);
        transfer.superseded = true;
        reply->abort();
        if (!target) {
            fail(transfer, Failure::SourceRejected);
            return;
        }
        // The source's headers stop at the first hop that leaves its origin.
        transfer.crossOrigin = transfer.crossOrigin || !target->sameOrigin;
        transfer.url = target->url;
        ++transfer.hops;
        send(transfer);
        return;
    }
    const Classified verdict = classify(status);
    if (verdict.verdict != Verdict::Ok) {
        transfer.superseded = true;
        reply->abort();
        if (verdict.verdict == Verdict::Retryable) {
            retryOrFail(transfer, verdict.failure);
        } else {
            fail(transfer, verdict.failure);
        }
        return;
    }

    const auto startOver = [&transfer, &record] {
        transfer.part.resize(0);
        transfer.part.seek(0);
        transfer.offset = 0;
        transfer.synced = 0;
        record.downloadedBytes = 0;
        transfer.rate->reset(transfer.clock.elapsed(), 0);
    };
    const QString validator =
        validatorOf(reply->rawHeader("ETag"), reply->rawHeader("Last-Modified"));
    quint64 total = 0;
    if (status == 206) {
        const auto range =
            parseContentRange(QString::fromLatin1(reply->rawHeader("Content-Range")));
        // A resume must continue the saved object; a fresh start only needs
        // the range it asked for.
        const bool resuming = transfer.offset > 0;
        const QString saved = resuming ? record.validator.value_or(QString()) : QString();
        const ExpectedRange expected{transfer.offset, resuming ? record.totalBytes : 0, saved};
        if (!continuesObject(range, reply->rawHeader("Content-Length"), validator, expected)) {
            transfer.superseded = true;
            reply->abort();
            fail(transfer, Failure::InvalidRange);
            return;
        }
        // Resolver links redirect to the debrid host's own origin, so a resume
        // of them crosses one. A ranged answer from there that does not name
        // the saved validator may describe another object: take the whole
        // file from the original link instead.
        if (resuming && transfer.crossOrigin && (saved.isEmpty() || validator != saved)) {
            transfer.superseded = true;
            reply->abort();
            startOver();
            transfer.crossOrigin = false;
            transfer.hops = 0;
            transfer.url = QUrl(transfer.source.url);
            send(transfer);
            return;
        }
        total = range->total;
    } else {
        const QByteArray length = reply->rawHeader("Content-Length").trimmed();
        total = length.isEmpty() ? 0 : length.toULongLong();
    }
    // Refused before a byte is kept: taken as the film, the placeholder
    // would finish as a download that plays a few seconds.
    if (isStandInForVideo(total, record.media.videoSize)) {
        transfer.superseded = true;
        reply->abort();
        fail(transfer, Failure::SourceNotReady);
        return;
    }
    if (status != 206 && transfer.offset > 0) {
        // The whole file, whatever was asked for: start over.
        startOver();
    }
    // A whole-file answer that states no length leaves the size unknown; the
    // end of its body is the end of the file, whatever an earlier answer said.
    record.totalBytes = total;
    // A resumed range that names no validator still continues the object the
    // saved one names (checked above), so that one stays for the next resume.
    const bool continuedUnnamed = validator.isEmpty() && status == 206 && transfer.offset > 0;
    if (!continuedUnnamed) {
        record.validator = validator.isEmpty() ? std::nullopt : std::optional(validator);
    }
    if (total > 0) {
        const QStorageInfo storage(record.rootPath);
        const quint64 needed = total - std::min(total, transfer.offset);
        if (storage.isValid() &&
            static_cast<quint64>(storage.bytesAvailable()) < needed + options_.spaceReserve) {
            transfer.superseded = true;
            reply->abort();
            fail(transfer, Failure::StorageFull);
            return;
        }
    }
    transfer.headersOk = true;
    transfer.stall.start(options_.stallMs);
    touch(record);
    save();
    announce(record);
    // A source that states the size, vouches for it and serves ranges is
    // fetched over several connections from here.
    const bool rangesOffered =
        status == 206 ||
        reply->rawHeader("Accept-Ranges").trimmed().compare("bytes", Qt::CaseInsensitive) == 0;
    if (options_.maxConnections > 1 && !transfer.noSegments && rangesOffered &&
        record.validator.has_value() && total >= 2 * options_.minSplitBytes) {
        // What the first connection already delivered stays; it stops here.
        // The table goes down first and the part grows after it, so a part
        // that reached full length is never without the table that says
        // which of its bytes are real.
        transfer.part.flush();
        SegmentTable table = SegmentTable::contiguous(transfer.offset, total);
        // Sparse first, so later writes far into the part do not wait while
        // the system zero-fills everything before them.
        markSparse(transfer.part);
        if (writeTable(record.partPath(), table, total, *record.validator) &&
            transfer.part.resize(static_cast<qint64>(total))) {
            transfer.superseded = true;
            reply->abort();
            startSegmented(transfer, std::move(table));
            return;
        }
        removeTable(record.partPath());
    }
    // Whatever arrived with the headers.
    onData(transfer);
}

void DownloadEngine::onData(Transfer& transfer) {
    QNetworkReply* const reply = transfer.reply;
    if (!transfer.headersOk) {
        return;
    }
    Record& record = records_[transfer.jobId];
    const QByteArray chunk = reply->readAll();
    if (chunk.isEmpty()) {
        return;
    }
    const auto size = static_cast<quint64>(chunk.size());
    if (transfer.space.has_value() &&
        !transfer.space->admit(size,
                               spaceNeeded(false, size, record.downloadedBytes, record.totalBytes,
                                           record.media.videoSize),
                               transfer.clock.elapsed())) {
        transfer.superseded = true;
        reply->abort();
        fail(transfer, Failure::StorageFull);
        return;
    }
    if (transfer.part.write(chunk) != chunk.size()) {
        const QStorageInfo storage(record.rootPath);
        transfer.superseded = true;
        reply->abort();
        fail(transfer,
             storage.isValid() && storage.bytesAvailable() < static_cast<qint64>(chunk.size())
                 ? Failure::StorageFull
                 : Failure::Unknown);
        return;
    }
    record.downloadedBytes += static_cast<quint64>(chunk.size());
    transfer.stall.start(options_.stallMs);
    reportRate(transfer);
}

void DownloadEngine::onFinished(Transfer& transfer) {
    QNetworkReply* const reply = transfer.reply;
    transfer.first.stop();
    if (reply->error() != QNetworkReply::NoError && !transfer.headersOk) {
        // Never got an answer worth keeping (a status failure was handled
        // with the headers): the connection itself failed.
        retryOrFail(transfer, Failure::Network);
        return;
    }
    onData(transfer);
    // Reading the last bytes can end the transfer (a full disk, a failed
    // write), which frees it: nothing of it may be touched after that.
    if (active_.get() != &transfer) {
        return;
    }
    Record& record = records_[transfer.jobId];
    if (reply->error() != QNetworkReply::NoError) {
        retryOrFail(transfer, Failure::Network);
        return;
    }
    if (record.totalBytes > 0 && record.downloadedBytes < record.totalBytes) {
        // Cut short: ask for the rest.
        retryOrFail(transfer, Failure::Network);
        return;
    }
    if (record.totalBytes > 0 && record.downloadedBytes > record.totalBytes) {
        fail(transfer, Failure::Unknown);
        return;
    }
    // A source that stated no size is judged by what arrived: nothing at
    // all, or a clip far too small for the video the add-on described, is a
    // placeholder and never a finished download.
    if (record.totalBytes == 0 && (record.downloadedBytes == 0 ||
                                   isStandInForVideo(record.downloadedBytes,
                                                     record.media.videoSize))) {
        refuseStandIn(transfer);
        return;
    }
    complete(transfer);
}

void DownloadEngine::refuseStandIn(Transfer& transfer) {
    Record& record = records_[transfer.jobId];
    // Its bytes are not the start of the video: a retry begins from nothing.
    transfer.part.resize(0);
    transfer.synced = 0;
    record.downloadedBytes = 0;
    record.totalBytes = 0;
    record.validator.reset();
    fail(transfer, Failure::SourceNotReady);
}

void DownloadEngine::retryOrFail(Transfer& transfer, Failure failure) {
    if (transfer.run) {
        transfer.run->stop();
        transfer.run.reset();
    }
    if (transfer.reply) {
        transfer.superseded = true;
        transfer.reply->abort();
    }
    transfer.first.stop();
    transfer.stall.stop();
    if (transfer.attempt >= kTransferAttempts) {
        fail(transfer, failure);
        return;
    }
    const int delay = options_.retryDelayMs * transfer.attempt;
    ++transfer.attempt;
    transfer.retry.start(delay);
}

void DownloadEngine::tryAgain(Transfer& transfer) {
    Record& record = records_[transfer.jobId];
    // What is on disk resumes only with a validator; without one the file starts over.
    transfer.part.flush();
    const qint64 onDisk = transfer.part.size();
    Restored restored = restoreTable(record, onDisk);
    if (arrivedWhole(record, onDisk, restored)) {
        record.downloadedBytes = record.totalBytes;
        complete(transfer);
        return;
    }
    transfer.offset = resumeOffset(record, onDisk, restored);
    if (!restored.table.has_value() && transfer.offset < static_cast<quint64>(onDisk)) {
        transfer.part.resize(static_cast<qint64>(transfer.offset));
    }
    transfer.part.seek(static_cast<qint64>(transfer.offset));
    transfer.synced = std::min(transfer.synced, transfer.offset);
    record.downloadedBytes = transfer.offset;
    transfer.crossOrigin = false;
    transfer.hops = 0;
    transfer.url = QUrl(transfer.source.url);
    transfer.rate->reset(transfer.clock.elapsed(), transfer.offset);
    if (restored.table.has_value()) {
        startSegmented(transfer, std::move(*restored.table));
        return;
    }
    send(transfer);
}

void DownloadEngine::complete(Transfer& transfer) {
    Record& record = records_[transfer.jobId];
    // The last buffered bytes must reach the disk before the file is named
    // done: a write that fails here (a drive removed, a disk full) would
    // otherwise leave zeros at its end.
    if (transfer.part.isOpen() && !syncFile(transfer.part)) {
        const QStorageInfo storage(record.rootPath);
        fail(transfer, storage.isValid() && storage.bytesAvailable() <= 0 ? Failure::StorageFull
                                                                          : Failure::Unknown);
        return;
    }
    transfer.part.close();
    const QString part = record.partPath();
    const QString target = record.target();
    removeTable(part);
    if (!QFile::rename(part, target)) {
        fail(transfer, Failure::Unknown);
        return;
    }
    record.status = Status::Done;
    record.failure.reset();
    record.bytesPerSecond = 0;
    record.totalBytes = std::max(record.totalBytes, record.downloadedBytes);
    touch(record);
    const std::optional<SubtitleRequest> subtitle = transfer.source.subtitle;
    const bool fetchesSubtitle = subtitle.has_value() && isHttpUrl(subtitle->url);
    // The sealed request goes once the subtitle has been tried: until then it
    // holds the subtitle's address, so a quit in between tries again at the
    // next launch rather than losing it.
    if (!fetchesSubtitle) {
        removeRequest(transfer.jobId);
    }
    const Record done = record;
    stopTransfer(true);
    save();
    announce(done);
    if (fetchesSubtitle) {
        fetchSubtitle(done.jobId, *subtitle, SubtitleEnd::ReleaseRequest);
    }
    savePictures();
    // The file this one replaced goes now that the new one is whole.
    QStringList backups;
    for (const Record& other : records_) {
        if (other.replacedBy == done.jobId) {
            backups.append(other.jobId);
        }
    }
    for (const QString& id : backups) {
        remove(id);
    }
    QTimer::singleShot(0, this, &DownloadEngine::pump);
}

void DownloadEngine::attachSubtitle(const QString& jobId, const SubtitleRequest& subtitle) {
    const auto found = records_.constFind(jobId);
    if (found == records_.constEnd() || !isHttpUrl(subtitle.url)) {
        return;
    }
    if (found->status == Status::Done) {
        fetchSubtitle(jobId, subtitle);
        return;
    }
    // Under way: it joins the sealed request and is saved when the video is.
    std::optional<SourceRequest> request = readRequest(jobId);
    if (!request.has_value()) {
        return;
    }
    request->subtitle = subtitle;
    writeRequest(jobId, *request);
    if (active_ && active_->jobId == jobId) {
        active_->source.subtitle = subtitle;
    }
}

std::optional<QString> DownloadEngine::subtitleFile(const QString& jobId) const {
    const auto found = records_.constFind(jobId);
    if (found == records_.constEnd() || found->status != Status::Done ||
        !found->subtitleFileName.has_value()) {
        return std::nullopt;
    }
    const QString path = QDir(found->rootPath).filePath(*found->subtitleFileName);
    if (!QFileInfo::exists(path) || !isContained(path, resolveRoots(approvedRoots()))) {
        return std::nullopt;
    }
    return path;
}

void DownloadEngine::fetchSubtitle(const QString& jobId, const SubtitleRequest& subtitle,
                                   SubtitleEnd end) {
    constexpr qint64 kMaximumSubtitleBytes = 5LL * 1024 * 1024;
    QNetworkRequest request{QUrl(subtitle.url)};
    request.setTransferTimeout(30'000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    for (auto it = subtitle.headers.cbegin(); it != subtitle.headers.cend(); ++it) {
        request.setRawHeader(it.key().toUtf8(), it.value().toUtf8());
    }
    QNetworkReply* const reply = network_.get(request);
    // Stopped as soon as it is too big, not once it has all arrived: a
    // source that never stops sending would otherwise grow the process
    // without bound, since the timeout only fires when nothing moves.
    connect(reply, &QNetworkReply::downloadProgress, this, [reply](qint64 received, qint64 total) {
        if (received > kMaximumSubtitleBytes || total > kMaximumSubtitleBytes) {
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, jobId, subtitle, end] {
        reply->deleteLater();
        // Tried, whatever came of it: the request is not needed any more.
        if (end == SubtitleEnd::ReleaseRequest && records_.contains(jobId) &&
            records_.value(jobId).status == Status::Done) {
            removeRequest(jobId);
        }
        if (reply->error() != QNetworkReply::NoError) {
            return;
        }
        const QByteArray body = reply->read(kMaximumSubtitleBytes + 1);
        const auto found = records_.find(jobId);
        if (body.isEmpty() || body.size() > kMaximumSubtitleBytes || found == records_.end() ||
            found->status != Status::Done) {
            return;
        }
        // Named after the video, with the language, in the video's own folder.
        const QString extension = subtitleExtension(subtitle.url);
        const QString language = safeLanguage(subtitle.lang);
        QString stem = found->fileName;
        stem.truncate(stem.lastIndexOf(u'.') > 0 ? stem.lastIndexOf(u'.') : stem.size());
        const QString name = u"%1.%2.%3"_s.arg(stem, language, extension);
        const QString target = QDir(found->rootPath).filePath(name);
        if (!isContained(target, resolveRoots(approvedRoots()))) {
            return;
        }
        QSaveFile file(target);
        if (!file.open(QIODevice::WriteOnly) || file.write(body) != body.size() || !file.commit()) {
            return;
        }
        // A subtitle saved before under another name (another language or
        // format) gives way to this one.
        if (found->subtitleFileName.has_value() && *found->subtitleFileName != name) {
            const QString previous = QDir(found->rootPath).filePath(*found->subtitleFileName);
            if (isContained(previous, resolveRoots(approvedRoots()))) {
                QFile::remove(previous);
            }
        }
        found->subtitleFileName = name;
        found->subtitleLang = language;
        touch(*found);
        save();
        announce(*found);
    });
}

void DownloadEngine::fail(Transfer& transfer, Failure failure) {
    Record& record = records_[transfer.jobId];
    record.status = Status::Failed;
    record.failure = failure;
    record.bytesPerSecond = 0;
    touch(record);
    const Record failed = record;
    stopTransfer(true);
    save();
    announce(failed);
    QTimer::singleShot(0, this, &DownloadEngine::pump);
}

void DownloadEngine::syncPart() {
    if (!active_ || active_->run || !active_->part.isOpen() || !active_->headersOk) {
        return;
    }
    Transfer& transfer = *active_;
    const quint64 written = records_.value(transfer.jobId).downloadedBytes;
    if (written != transfer.synced && syncFile(transfer.part)) {
        transfer.synced = written;
        dirty_ = true;
    }
}

void DownloadEngine::stopTransfer(bool keepPart) {
    if (!active_) {
        return;
    }
    Transfer& transfer = *active_;
    transfer.superseded = true;
    transfer.first.stop();
    transfer.stall.stop();
    if (transfer.reply) {
        transfer.reply->abort();
    }
    if (transfer.run) {
        // Saves the table, so a paused download resumes by piece.
        transfer.run->stop();
        transfer.run.reset();
    }
    // What arrived is on the disk before its count is stored.
    if (keepPart) {
        syncPart();
    }
    transfer.part.flush();
    transfer.part.close();
    if (!keepPart) {
        QFile::remove(transfer.part.fileName());
        removeTable(transfer.part.fileName());
    }
    // The reply's own `finished` runs from the event loop and finds no
    // current transfer.
    active_.reset();
}

}  // namespace halo::core::downloads
