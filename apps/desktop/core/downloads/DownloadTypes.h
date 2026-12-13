#pragma once

#include <QHash>
#include <QJsonObject>
#include <QString>

#include <optional>

namespace halo::core::downloads {

/// The records of the download engine, in the JSON shapes of the Tauri app's
/// engine (`downloads.rs`), so an index written by one is read by the other.

enum class Status { Queued, Downloading, Paused, Done, Failed };

/// The pictures saved beside a finished video: the title's logo and its
/// 16:9 art (an episode still, else the title's backdrop).
enum class SidecarKind { Logo, Art };

enum class Failure {
    SourceExpired,
    StorageFull,
    InvalidRange,
    MissingFile,
    Network,
    ServerUnavailable,
    SourceRejected,
    ProtectedRequestCorrupt,
    /// The source sent a short placeholder clip in place of the video.
    SourceNotReady,
    Unknown,
};

[[nodiscard]] QString statusName(Status status);
[[nodiscard]] std::optional<Status> statusFromName(const QString& name);
[[nodiscard]] QString failureName(Failure failure);
[[nodiscard]] std::optional<Failure> failureFromName(const QString& name);
/// What a person is told about a failure.
[[nodiscard]] QString failureMessage(Failure failure);
/// Failures a retry of the same request cannot fix.
[[nodiscard]] bool requiresNewSource(Failure failure);
/// Whether a source's stated size marks a placeholder clip rather than the
/// video the add-on described: under 5 MiB and under a hundredth of a size
/// hint of at least 500 MiB. Without a hint nothing is judged.
[[nodiscard]] bool isStandInForVideo(quint64 statedTotal, std::optional<quint64> sizeHint);

/// What a download is of.
struct Media {
    QString videoId;
    QString itemId;
    QString mediaType;
    std::optional<QString> metaId;
    QString title;
    std::optional<QString> showName;
    std::optional<QString> episodeLabel;
    std::optional<QString> poster;
    std::optional<QString> landscapeArtwork;
    std::optional<QString> addonId;
    std::optional<QString> bingeGroup;
    std::optional<QString> filename;
    std::optional<quint64> videoSize;
    std::optional<QString> videoHash;
    std::optional<QString> streamName;
    std::optional<QString> streamTitle;

    [[nodiscard]] QJsonObject toJson() const;
    [[nodiscard]] static std::optional<Media> fromJson(const QJsonObject& object);
};

struct SubtitleRequest {
    QString url;
    QString lang;
    QString id;
    QHash<QString, QString> headers;
};

/// Where the video comes from, kept in the sealed vault and never in the index.
struct SourceRequest {
    QString url;
    QHash<QString, QString> headers;
    std::optional<SubtitleRequest> subtitle;

    [[nodiscard]] QByteArray toJson() const;
    [[nodiscard]] static std::optional<SourceRequest> fromJson(const QByteArray& bytes);
};

struct StartRequest {
    Media media;
    SourceRequest source;
    bool replaceExisting = false;
};

/// One row of the index.
struct Record {
    QString jobId;
    QString accountKey;
    Media media;
    QString fileName;
    std::optional<QString> subtitleFileName;
    std::optional<QString> subtitleLang;
    QString rootPath;
    Status status = Status::Queued;
    quint64 totalBytes = 0;
    quint64 downloadedBytes = 0;
    std::optional<QString> validator;
    QString sourceFingerprint;
    std::optional<Failure> failure;
    bool explicitPause = false;
    quint64 createdAt = 0;
    quint64 updatedAt = 0;
    /// Live like the rate: never stored.
    quint64 bytesPerSecond = 0;
    bool pendingDeletion = false;
    /// Set on a finished download while its replacement is being fetched: the
    /// job id of that replacement. The old file is kept, out of the list,
    /// until the replacement is done, and comes back if it is cancelled.
    QString replacedBy;

    [[nodiscard]] QJsonObject toJson() const;
    [[nodiscard]] static std::optional<Record> fromJson(const QJsonObject& object);
    /// The video file this record names.
    [[nodiscard]] QString target() const;
    [[nodiscard]] QString partPath() const;
};

}  // namespace halo::core::downloads
