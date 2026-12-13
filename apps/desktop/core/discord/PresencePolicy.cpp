#include "discord/PresencePolicy.h"

#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>

#include <atomic>
#include <cmath>

namespace halo::core::discord {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

/// Control characters become spaces, then outer spaces go.
QString cleanText(const QString& value) {
    QString cleaned = value;
    for (QChar& character : cleaned) {
        if (character.unicode() < 0x20 || character.unicode() == 0x7F) {
            character = u' ';
        }
    }
    qsizetype first = 0;
    qsizetype last = cleaned.size();
    while (first < last && cleaned.at(first) == u' ') {
        ++first;
    }
    while (last > first && cleaned.at(last - 1) == u' ') {
        --last;
    }
    return cleaned.mid(first, last - first);
}

/// Cleaned and cut to Discord's byte limit on a character boundary, in one
/// pass: an add-on's title can be any length, and this runs every second
/// during playback.
QString truncateText(const QString& value) {
    const QString text = cleanText(value);
    qsizetype bytes = 0;
    qsizetype kept = 0;
    while (kept < text.size()) {
        const char16_t unit = text.at(kept).unicode();
        qsizetype units = 1;
        qsizetype size = 3;
        if (unit < 0x80) {
            size = 1;
        } else if (unit < 0x800) {
            size = 2;
        } else if (QChar::isHighSurrogate(unit) && kept + 1 < text.size() &&
                   text.at(kept + 1).isLowSurrogate()) {
            // A pair is one character of four bytes, kept or cut whole.
            size = 4;
            units = 2;
        }
        // Anything else, a lone surrogate included, is three bytes in UTF-8.
        if (bytes + size > kMaximumTextBytes) {
            break;
        }
        bytes += size;
        kept += units;
    }
    return text.left(kept);
}

QString joinEpisode(const PresenceMedia& media) {
    const QString episode = cleanText(media.episodeLabel);
    const QString title = cleanText(media.title);
    if (episode.isEmpty()) {
        return title;
    }
    return title.isEmpty() ? episode : episode + u" · "_s + title;
}

bool isPublicIpv4(quint32 address) {
    const int first = static_cast<int>((address >> 24) & 0xFF);
    const int second = static_cast<int>((address >> 16) & 0xFF);
    return first != 0 && first != 10 && first != 127 && first < 224 &&
           !(first == 100 && second >= 64 && second <= 127) && !(first == 169 && second == 254) &&
           !(first == 172 && second >= 16 && second <= 31) &&
           !(first == 192 && (second == 0 || second == 2 || second == 168)) &&
           !(first == 198 && (second == 18 || second == 19 || second == 51)) &&
           !(first == 203 && second == 0);
}

bool isPublicIpv6(const QHostAddress& address) {
    const Q_IPV6ADDR bytes = address.toIPv6Address();
    const quint8 first = bytes[0];
    const bool linkLocal = first == 0xFE && (bytes[1] & 0xC0) == 0x80;
    const bool multicast = first == 0xFF;
    return !(address.isLoopback() || address.isNull() || address == QHostAddress::AnyIPv6 ||
             linkLocal || multicast) &&
           (first & 0xFE) != 0xFC;
}

std::optional<PlaybackKind> playbackKind(const PlaybackSnapshot& snapshot) {
    if (snapshot.fileSerial == 0 || snapshot.ended) {
        return std::nullopt;
    }
    if (snapshot.buffering) {
        return PlaybackKind::Buffering;
    }
    return snapshot.paused ? PlaybackKind::Paused : PlaybackKind::Playing;
}

double positiveOr(double value, double fallback) {
    return std::isfinite(value) && value > 0.0 ? value : fallback;
}

QString nextNonce(qint64 processId) {
    static std::atomic<quint64> sequence{0};
    return u"%1:%2"_s.arg(processId).arg(++sequence);
}

}  // namespace

bool Activity::sameIdentity(const Activity& other) const {
    return details == other.details && state == other.state && artworkUrl == other.artworkUrl &&
           playback == other.playback && fileSerial == other.fileSerial &&
           seekSerial == other.seekSerial && std::abs(playbackRate - other.playbackRate) < 0.001;
}

QString publicArtworkUrl(const QString& value) {
    if (value.isEmpty() || value.size() > 2048) {
        return {};
    }
    const QUrl url(value, QUrl::StrictMode);
    if (!url.isValid() || url.scheme() != u"https"_s || !url.userInfo().isEmpty() ||
        url.hasQuery() || url.hasFragment()) {
        return {};
    }
    const QString host = url.host().toLower();
    if (host.isEmpty()) {
        return {};
    }
    QHostAddress address;
    bool publicHost = false;
    if (address.setAddress(host)) {
        publicHost = address.protocol() == QAbstractSocket::IPv4Protocol
                         ? isPublicIpv4(address.toIPv4Address())
                         : isPublicIpv6(address);
    } else {
        publicHost = host != u"localhost"_s && !host.endsWith(u".localhost"_s) &&
                     !host.endsWith(u".local"_s) && !host.endsWith(u".internal"_s) &&
                     !host.endsWith(u".lan"_s);
    }
    return publicHost ? url.toString() : QString();
}

std::optional<Activity> buildActivity(const PresenceMedia& media, const PlaybackSnapshot& snapshot,
                                      qint64 nowSeconds) {
    const std::optional<PlaybackKind> kind = playbackKind(snapshot);
    if (!kind.has_value()) {
        return std::nullopt;
    }
    const bool series = cleanText(media.mediaType).toLower() == u"series"_s;
    QString details = cleanText(series ? media.showName : media.title);
    const QString episodeText = series ? joinEpisode(media) : u"Movie"_s;
    if (details.isEmpty() && series) {
        details = cleanText(media.title);
    }
    details = truncateText(details);
    QString episode = truncateText(episodeText);
    if (details.isEmpty()) {
        return std::nullopt;
    }
    QString suffix;
    if (*kind == PlaybackKind::Paused) {
        suffix = u"Paused"_s;
    } else if (*kind == PlaybackKind::Buffering) {
        suffix = u"Buffering"_s;
    }
    if (!suffix.isEmpty()) {
        episode = episode.isEmpty() ? suffix : episode + u" · "_s + suffix;
    }
    Activity activity;
    activity.details = details;
    activity.state = truncateText(episode);
    activity.artworkUrl = publicArtworkUrl(media.posterUrl);
    activity.playback = *kind;
    activity.positionSeconds = positiveOr(snapshot.positionSeconds, 0.0);
    activity.durationSeconds = positiveOr(snapshot.durationSeconds, 0.0);
    activity.playbackRate = positiveOr(snapshot.speed, 1.0);
    activity.fileSerial = snapshot.fileSerial;
    activity.seekSerial = snapshot.seekSerial;
    activity.capturedAt = nowSeconds;
    return activity;
}

QString serializeSetActivity(const Activity& activity, qint64 processId) {
    const bool usePoster = !activity.artworkUrl.isEmpty();
    QJsonObject presence;
    presence.insert(u"details"_s, activity.details);
    if (!activity.state.isEmpty()) {
        presence.insert(u"state"_s, activity.state);
    }
    presence.insert(u"assets"_s,
                    QJsonObject{{u"large_image"_s, usePoster ? activity.artworkUrl
                                                             : QString::fromLatin1(kArtworkKey)},
                                {u"large_text"_s, usePoster ? activity.details : u"Halo"_s}});
    presence.insert(u"instance"_s, false);
    // Discord activity type 3 is Watching; omitting it defaults to Playing.
    presence.insert(u"type"_s, 3);
    if (activity.playback == PlaybackKind::Playing) {
        const double rate = activity.playbackRate;
        QJsonObject timestamps;
        timestamps.insert(
            u"start"_s, static_cast<double>(activity.capturedAt -
                                            static_cast<qint64>(activity.positionSeconds / rate)));
        if (activity.durationSeconds > activity.positionSeconds) {
            const double remaining = (activity.durationSeconds - activity.positionSeconds) / rate;
            timestamps.insert(u"end"_s, static_cast<double>(activity.capturedAt +
                                                            static_cast<qint64>(remaining)));
        }
        presence.insert(u"timestamps"_s, timestamps);
    }
    const QJsonObject command{{u"cmd"_s, u"SET_ACTIVITY"_s},
                              {u"nonce"_s, nextNonce(processId)},
                              {u"args"_s, QJsonObject{{u"pid"_s, static_cast<double>(processId)},
                                                      {u"activity"_s, presence}}}};
    return QString::fromUtf8(QJsonDocument(command).toJson(QJsonDocument::Compact));
}

QString serializeClearActivity(qint64 processId) {
    const QJsonObject command{{u"cmd"_s, u"SET_ACTIVITY"_s},
                              {u"nonce"_s, nextNonce(processId)},
                              {u"args"_s, QJsonObject{{u"pid"_s, static_cast<double>(processId)},
                                                      {u"activity"_s, QJsonValue::Null}}}};
    return QString::fromUtf8(QJsonDocument(command).toJson(QJsonDocument::Compact));
}

QString withFallbackArtwork(const QString& payload, qint64 processId) {
    QJsonObject root = QJsonDocument::fromJson(payload.toUtf8()).object();
    QJsonObject args = root.value(u"args"_s).toObject();
    QJsonObject activity = args.value(u"activity"_s).toObject();
    if (!activity.contains(u"assets"_s)) {
        return {};
    }
    QJsonObject assets = activity.value(u"assets"_s).toObject();
    if (assets.value(u"large_image"_s).toString() == QString::fromLatin1(kArtworkKey)) {
        activity.remove(u"assets"_s);
    } else {
        assets.insert(u"large_image"_s, QString::fromLatin1(kArtworkKey));
        assets.insert(u"large_text"_s, u"Halo"_s);
        activity.insert(u"assets"_s, assets);
    }
    args.insert(u"activity"_s, activity);
    root.insert(u"args"_s, args);
    root.insert(u"nonce"_s, nextNonce(processId));
    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Compact));
}

}  // namespace halo::core::discord
