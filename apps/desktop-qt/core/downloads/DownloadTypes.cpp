#include "downloads/DownloadTypes.h"

#include "api/Json.h"

#include <QJsonDocument>

namespace halo::core::downloads {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

struct Named {
    int value;
    const char16_t* name;
};

constexpr Named kStatuses[] = {{static_cast<int>(Status::Queued), u"queued"},
                               {static_cast<int>(Status::Downloading), u"downloading"},
                               {static_cast<int>(Status::Paused), u"paused"},
                               {static_cast<int>(Status::Done), u"done"},
                               {static_cast<int>(Status::Failed), u"failed"}};

constexpr Named kFailures[] = {
    {static_cast<int>(Failure::SourceExpired), u"source_expired"},
    {static_cast<int>(Failure::StorageFull), u"storage_full"},
    {static_cast<int>(Failure::InvalidRange), u"invalid_range"},
    {static_cast<int>(Failure::MissingFile), u"missing_file"},
    {static_cast<int>(Failure::Network), u"network"},
    {static_cast<int>(Failure::ServerUnavailable), u"server_unavailable"},
    {static_cast<int>(Failure::SourceRejected), u"source_rejected"},
    {static_cast<int>(Failure::ProtectedRequestCorrupt), u"protected_request_corrupt"},
    {static_cast<int>(Failure::SourceNotReady), u"source_not_ready"},
    {static_cast<int>(Failure::Unknown), u"unknown"}};

void put(QJsonObject& object, const QString& key, const std::optional<QString>& value) {
    object.insert(key, value.has_value() ? QJsonValue(*value) : QJsonValue(QJsonValue::Null));
}

std::optional<QString> text(const QJsonObject& object, const QString& key) {
    return json::optionalString(object, key);
}

QJsonObject headersToJson(const QHash<QString, QString>& headers) {
    QJsonObject object;
    for (auto it = headers.cbegin(); it != headers.cend(); ++it) {
        object.insert(it.key(), it.value());
    }
    return object;
}

QHash<QString, QString> headersFromJson(const QJsonObject& object) {
    QHash<QString, QString> headers;
    for (auto it = object.begin(); it != object.end(); ++it) {
        if (it.value().isString()) {
            headers.insert(it.key(), it.value().toString());
        }
    }
    return headers;
}

}  // namespace

QString statusName(Status status) {
    return QString::fromUtf16(kStatuses[static_cast<int>(status)].name);
}

std::optional<Status> statusFromName(const QString& name) {
    for (const Named& entry : kStatuses) {
        if (name == QString::fromUtf16(entry.name)) {
            return static_cast<Status>(entry.value);
        }
    }
    return std::nullopt;
}

QString failureName(Failure failure) {
    return QString::fromUtf16(kFailures[static_cast<int>(failure)].name);
}

std::optional<Failure> failureFromName(const QString& name) {
    for (const Named& entry : kFailures) {
        if (name == QString::fromUtf16(entry.name)) {
            return static_cast<Failure>(entry.value);
        }
    }
    return std::nullopt;
}

QString failureMessage(Failure failure) {
    switch (failure) {
    case Failure::SourceExpired:
        return QObject::tr("This source has expired. Choose a source again to continue.");
    case Failure::StorageFull:
        return QObject::tr("The device ran out of storage while downloading.");
    case Failure::InvalidRange:
        return QObject::tr("The source could not safely resume this download.");
    case Failure::MissingFile:
        return QObject::tr("This download is no longer on the device.");
    case Failure::Network:
        return QObject::tr("The download could not continue after repeated network failures.");
    case Failure::ServerUnavailable:
        return QObject::tr("The source is still unavailable after repeated retries.");
    case Failure::SourceRejected:
        return QObject::tr("The source refused this download.");
    case Failure::ProtectedRequestCorrupt:
        return QObject::tr(
            "The protected download request could not be read. Choose the source again.");
    case Failure::SourceNotReady:
        return QObject::tr("This source is not ready yet: it sent a short placeholder instead of "
                           "the video. Try again later or choose another source.");
    case Failure::Unknown:
        break;
    }
    return QObject::tr("This download could not be completed.");
}

bool requiresNewSource(Failure failure) {
    return failure == Failure::SourceExpired || failure == Failure::ProtectedRequestCorrupt ||
           failure == Failure::InvalidRange || failure == Failure::MissingFile;
}

bool isStandInForVideo(quint64 statedTotal, std::optional<quint64> sizeHint) {
    constexpr quint64 kSmallestJudgedHint = 500ULL * 1024 * 1024;
    constexpr quint64 kLargestStandIn = 5ULL * 1024 * 1024;
    if (statedTotal == 0 || !sizeHint.has_value() || *sizeHint < kSmallestJudgedHint) {
        return false;
    }
    return statedTotal < kLargestStandIn && statedTotal < *sizeHint / 100;
}

QJsonObject Media::toJson() const {
    QJsonObject object{{u"video_id"_s, videoId},
                       {u"item_id"_s, itemId},
                       {u"media_type"_s, mediaType},
                       {u"title"_s, title}};
    put(object, u"meta_id"_s, metaId);
    put(object, u"show_name"_s, showName);
    put(object, u"episode_label"_s, episodeLabel);
    put(object, u"poster"_s, poster);
    put(object, u"landscape_artwork"_s, landscapeArtwork);
    put(object, u"addon_id"_s, addonId);
    put(object, u"binge_group"_s, bingeGroup);
    put(object, u"filename"_s, filename);
    object.insert(u"video_size"_s, videoSize.has_value()
                                       ? QJsonValue(static_cast<double>(*videoSize))
                                       : QJsonValue(QJsonValue::Null));
    put(object, u"video_hash"_s, videoHash);
    put(object, u"stream_name"_s, streamName);
    put(object, u"stream_title"_s, streamTitle);
    return object;
}

std::optional<Media> Media::fromJson(const QJsonObject& object) {
    Media media;
    media.videoId = text(object, u"video_id"_s).value_or(QString());
    media.itemId = text(object, u"item_id"_s).value_or(QString());
    media.mediaType = text(object, u"media_type"_s).value_or(QString());
    media.title = text(object, u"title"_s).value_or(QString());
    if (media.videoId.isEmpty() || media.itemId.isEmpty()) {
        return std::nullopt;
    }
    media.metaId = text(object, u"meta_id"_s);
    media.showName = text(object, u"show_name"_s);
    media.episodeLabel = text(object, u"episode_label"_s);
    media.poster = text(object, u"poster"_s);
    media.landscapeArtwork = text(object, u"landscape_artwork"_s);
    media.addonId = text(object, u"addon_id"_s);
    media.bingeGroup = text(object, u"binge_group"_s);
    media.filename = text(object, u"filename"_s);
    if (const auto size = json::optionalInteger(object, u"video_size"_s); size && *size >= 0) {
        media.videoSize = static_cast<quint64>(*size);
    }
    media.videoHash = text(object, u"video_hash"_s);
    media.streamName = text(object, u"stream_name"_s);
    media.streamTitle = text(object, u"stream_title"_s);
    return media;
}

QByteArray SourceRequest::toJson() const {
    QJsonObject object{{u"url"_s, url}, {u"headers"_s, headersToJson(headers)}};
    if (subtitle.has_value()) {
        object.insert(u"subtitle"_s, QJsonObject{{u"url"_s, subtitle->url},
                                                 {u"lang"_s, subtitle->lang},
                                                 {u"id"_s, subtitle->id},
                                                 {u"headers"_s, headersToJson(subtitle->headers)}});
    }
    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

std::optional<SourceRequest> SourceRequest::fromJson(const QByteArray& bytes) {
    const QJsonDocument document = QJsonDocument::fromJson(bytes);
    if (!document.isObject()) {
        return std::nullopt;
    }
    const QJsonObject object = document.object();
    SourceRequest request;
    request.url = text(object, u"url"_s).value_or(QString());
    if (request.url.isEmpty()) {
        return std::nullopt;
    }
    request.headers = headersFromJson(object.value(u"headers"_s).toObject());
    if (object.value(u"subtitle"_s).isObject()) {
        const QJsonObject subtitle = object.value(u"subtitle"_s).toObject();
        request.subtitle =
            SubtitleRequest{text(subtitle, u"url"_s).value_or(QString()),
                            text(subtitle, u"lang"_s).value_or(QString()),
                            text(subtitle, u"id"_s).value_or(QString()),
                            headersFromJson(subtitle.value(u"headers"_s).toObject())};
    }
    return request;
}

QJsonObject Record::toJson() const {
    QJsonObject object{{u"job_id"_s, jobId},
                       {u"account_key"_s, accountKey},
                       {u"media"_s, media.toJson()},
                       {u"file_name"_s, fileName},
                       {u"root_path"_s, rootPath},
                       {u"status"_s, statusName(status)},
                       {u"total_bytes"_s, static_cast<double>(totalBytes)},
                       {u"downloaded_bytes"_s, static_cast<double>(downloadedBytes)},
                       {u"source_fingerprint"_s, sourceFingerprint},
                       {u"explicit_pause"_s, explicitPause},
                       {u"created_at"_s, static_cast<double>(createdAt)},
                       {u"updated_at"_s, static_cast<double>(updatedAt)},
                       {u"bytes_per_second"_s, 0},
                       {u"pending_deletion"_s, pendingDeletion}};
    put(object, u"subtitle_file_name"_s, subtitleFileName);
    put(object, u"subtitle_lang"_s, subtitleLang);
    put(object, u"validator"_s, validator);
    if (!replacedBy.isEmpty()) {
        object.insert(u"replaced_by"_s, replacedBy);
    }
    object.insert(u"failure"_s, failure.has_value() ? QJsonValue(failureName(*failure))
                                                    : QJsonValue(QJsonValue::Null));
    return object;
}

std::optional<Record> Record::fromJson(const QJsonObject& object) {
    Record record;
    record.jobId = text(object, u"job_id"_s).value_or(QString());
    record.accountKey = text(object, u"account_key"_s).value_or(QString());
    const auto media = Media::fromJson(object.value(u"media"_s).toObject());
    const auto status = statusFromName(text(object, u"status"_s).value_or(QString()));
    record.fileName = text(object, u"file_name"_s).value_or(QString());
    record.rootPath = text(object, u"root_path"_s).value_or(QString());
    if (record.jobId.isEmpty() || !media || !status || record.fileName.isEmpty() ||
        record.rootPath.isEmpty()) {
        return std::nullopt;
    }
    record.media = *media;
    record.status = *status;
    record.subtitleFileName = text(object, u"subtitle_file_name"_s);
    record.subtitleLang = text(object, u"subtitle_lang"_s);
    const auto whole = [&object](const QString& key) {
        const auto value = json::optionalInteger(object, key);
        return value && *value >= 0 ? static_cast<quint64>(*value) : quint64{0};
    };
    record.totalBytes = whole(u"total_bytes"_s);
    record.downloadedBytes = whole(u"downloaded_bytes"_s);
    record.validator = text(object, u"validator"_s);
    record.sourceFingerprint = text(object, u"source_fingerprint"_s).value_or(QString());
    if (const auto name = text(object, u"failure"_s)) {
        record.failure = failureFromName(*name);
    }
    record.explicitPause = json::booleanOr(object, u"explicit_pause"_s, false);
    record.createdAt = whole(u"created_at"_s);
    record.updatedAt = whole(u"updated_at"_s);
    record.pendingDeletion = json::booleanOr(object, u"pending_deletion"_s, false);
    record.replacedBy = text(object, u"replaced_by"_s).value_or(QString());
    return record;
}

QString Record::target() const {
    return rootPath + u'/' + fileName;
}

QString Record::partPath() const {
    return target() + u".part"_s;
}

}  // namespace halo::core::downloads
