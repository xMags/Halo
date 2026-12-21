#include "rules/StatusVideo.h"

#include <QObject>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

const QRegularExpression& acmestreamsStatus() {
    static const QRegularExpression pattern(
        u"^(downloading|download_failed|failed_[a-z_]+|limits_exceeded|blocked_access)_v\\d+\\.mp4\\z"_s);
    return pattern;
}

const QRegularExpression& acmeLibraryStatus() {
    static const QRegularExpression pattern(u"^([a-z0-9_-]+)\\.mp4\\z"_s);
    return pattern;
}

const QRegularExpression& playlistType() {
    static const QRegularExpression pattern(u"mpegurl|dash\\+xml"_s,
                                            QRegularExpression::CaseInsensitiveOption);
    return pattern;
}

bool onlyDigits(const QString& text) {
    static const QRegularExpression digits(u"^\\d+\\z"_s);
    return digits.match(text).hasMatch();
}

}  // namespace

std::optional<StatusVideoKind> statusVideoKind(const PlaybackAnswer& answer, bool bySize,
                                               std::optional<qint64> declaredBytes) {
    const QUrl url(answer.url, QUrl::StrictMode);
    if (!url.isValid() || url.scheme().isEmpty() || url.host().isEmpty()) {
        return std::nullopt;
    }
    if (url.host().toLower() == u"slate.elfhosted.com"_s) {
        return StatusVideoKind::Unknown;
    }

    const QStringList segments = url.path().split(u'/', Qt::SkipEmptyParts);
    const QString file = segments.isEmpty() ? QString() : segments.last().toLower();
    const QString folder =
        segments.size() >= 2 ? segments.at(segments.size() - 2).toLower() : QString();

    if (folder == u"videos"_s) {
        if (const auto acmestreams = acmestreamsStatus().match(file); acmestreams.hasMatch()) {
            const QString status = acmestreams.captured(1);
            if (status == u"downloading"_s) {
                return StatusVideoKind::Downloading;
            }
            return status == u"limits_exceeded"_s ? StatusVideoKind::Limit
                                                  : StatusVideoKind::Failed;
        }
    }

    if (folder == u"exceptions"_s && segments.size() >= 3 &&
        segments.at(segments.size() - 3).toLower() == u"static"_s) {
        if (const auto acmeLibrary = acmeLibraryStatus().match(file); acmeLibrary.hasMatch()) {
            static const QSet<QString> downloading{u"torrent_downloading"_s,
                                                   u"torrent_not_downloaded"_s};
            static const QSet<QString> limits{u"daily_download_limit"_s,
                                              u"exceed_remote_traffic_limit"_s, u"queue_full"_s,
                                              u"too_many_requests"_s, u"torrent_limit"_s};
            const QString status = acmeLibrary.captured(1);
            if (downloading.contains(status)) {
                return StatusVideoKind::Downloading;
            }
            return limits.contains(status) ? StatusVideoKind::Limit : StatusVideoKind::Failed;
        }
    }

    if (!bySize) {
        return std::nullopt;
    }
    // Playlists are tiny text files whatever they stream, so size says
    // nothing about them.
    const QString type = answer.contentType.value_or(QString()).toLower();
    if (type.startsWith(u"video/"_s) && !playlistType().match(type).hasMatch() &&
        answer.totalBytes.has_value() && *answer.totalBytes > 0 &&
        *answer.totalBytes < kStatusVideoMaxBytes && answer.totalBytes != declaredBytes) {
        return StatusVideoKind::Unknown;
    }
    return std::nullopt;
}

std::optional<qint64> totalBytesOf(int status, const QString& contentRange,
                                   const QString& contentLength) {
    if (status == 206) {
        const QString total = contentRange.section(u'/', 1, 1).trimmed();
        if (!onlyDigits(total)) {
            return std::nullopt;
        }
        return total.toLongLong();
    }
    if (status == 200) {
        const QString length = contentLength.trimmed();
        if (!onlyDigits(length)) {
            return std::nullopt;
        }
        return length.toLongLong();
    }
    return std::nullopt;
}

StatusVideoCopy statusVideoCopy(StatusVideoKind kind) {
    switch (kind) {
    case StatusVideoKind::Downloading:
        return {QObject::tr("Not ready yet"),
                QObject::tr("Your debrid service is still downloading this source, and it "
                            "can't tell how far along it is. Try again in a few minutes, or "
                            "pick another source.")};
    case StatusVideoKind::Failed:
        return {QObject::tr("This source didn't work"),
                QObject::tr("Your debrid service couldn't get this file. Pick another "
                            "source.")};
    case StatusVideoKind::Limit:
        return {QObject::tr("Debrid limit reached"),
                QObject::tr("Your debrid service has reached a download or usage limit. Try "
                            "again later, or pick another source.")};
    case StatusVideoKind::Unknown:
        break;
    }
    return {QObject::tr("Not ready to play"),
            QObject::tr("Your debrid service doesn't have this file ready. It may still be "
                        "downloading. Try again in a few minutes, or pick another source.")};
}

}  // namespace halo::core
