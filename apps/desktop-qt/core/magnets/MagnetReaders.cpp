#include "magnets/MagnetReaders.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>

#include <cmath>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

constexpr int kMaxId = 64;
constexpr int kMaxFileId = 32;
constexpr int kMaxReason = 40;
constexpr int kMaxName = 300;
constexpr int kMaxTitleName = 200;
constexpr int kMaxPlayUrl = 4096;
/// The server lists at most 200 video files.
constexpr int kMaxFiles = 200;
constexpr int kMaxSeason = 1000;
constexpr int kMaxEpisode = 10000;
constexpr int kMaxToken = 2048;
const QString kTmdbImagePrefix = u"https://image.tmdb.org/t/p/"_s;

/// Thrown inside this file only, so each check is one line; `readMagnet`
/// turns it into an error.
struct Refused {
    QString why;
};

[[noreturn]] void refuse(const QString& why) {
    throw Refused{why};
}

bool matches(const QString& pattern, const QString& text) {
    return QRegularExpression(pattern).match(text).hasMatch();
}

/// A field that is present must have the expected type; absent or null is fine.
std::optional<QJsonValue> field(const QJsonObject& object, const QString& key,
                                QJsonValue::Type type, const QString& why) {
    const QJsonValue value = object.value(key);
    if (value.isUndefined() || value.isNull()) {
        return std::nullopt;
    }
    if (value.type() != type) {
        refuse(why);
    }
    return value;
}

QJsonValue required(const QJsonObject& object, const QString& key, QJsonValue::Type type,
                    const QString& why) {
    const auto value = field(object, key, type, why);
    if (!value.has_value()) {
        refuse(why);
    }
    return *value;
}

/// Trimmed, control characters as spaces, cut at `maximum` (never on half of a surrogate pair).
QString displayText(const QString& raw, qsizetype maximum) {
    QString text = raw.trimmed().left(maximum);
    if (!text.isEmpty() && text.back().isHighSurrogate()) {
        text.chop(1);
    }
    for (QChar& character : text) {
        const char16_t code = character.unicode();
        if (code <= 0x1F || (code >= 0x7F && code <= 0x9F)) {
            character = u' ';
        }
    }
    while (text.endsWith(u' ')) {
        text.chop(1);
    }
    return text;
}

qint64 wholeSize(const QJsonObject& object, const QString& key, const QString& why) {
    const double number = required(object, key, QJsonValue::Double, why).toDouble();
    // A safe integer: at most 2^53 - 1.
    if (std::floor(number) != number || number < 0 || number > 9007199254740991.0) {
        refuse(why);
    }
    return static_cast<qint64>(number);
}

std::optional<int> smallCount(const QJsonObject& object, const QString& key, int maximum,
                              const QString& why) {
    const auto value = field(object, key, QJsonValue::Double, why);
    if (!value.has_value()) {
        return std::nullopt;
    }
    const double number = value->toDouble();
    if (std::floor(number) != number || number < 0 || number > maximum) {
        refuse(why);
    }
    return static_cast<int>(number);
}

bool isPlainId(const QString& text, int maximum) {
    return !text.isEmpty() && text.size() <= maximum && matches(u"^[A-Za-z0-9_-]+\\z"_s, text);
}

struct Origin {
    QString scheme;
    QString host;
    QString port;
    /// What follows the authority: empty, or from its `/`, `?` or `#` on.
    QString rest;
};

/// scheme://host[:port] of an absolute http(s) link. No user name or
/// password, no white space or control characters, a host of letters,
/// digits, dots and hyphens (or a bracketed IPv6 literal).
std::optional<Origin> originOf(const QString& url) {
    const qsizetype schemeEnd = url.indexOf(u"://"_s);
    if (schemeEnd <= 0) {
        return std::nullopt;
    }
    const QString scheme = url.left(schemeEnd).toLower();
    if (scheme != u"http"_s && scheme != u"https"_s) {
        return std::nullopt;
    }
    const QString afterScheme = url.mid(schemeEnd + 3);
    qsizetype authorityEnd = -1;
    for (qsizetype index = 0; index < afterScheme.size(); ++index) {
        const QChar unit = afterScheme.at(index);
        if (unit == u'/' || unit == u'?' || unit == u'#') {
            authorityEnd = index;
            break;
        }
    }
    const QString authority = authorityEnd < 0 ? afterScheme : afterScheme.left(authorityEnd);
    const QString rest = authorityEnd < 0 ? QString() : afterScheme.mid(authorityEnd);
    if (authority.isEmpty()) {
        return std::nullopt;
    }
    QString host = authority;
    QString port;
    bool portGiven = false;
    if (authority.startsWith(u'[')) {
        const qsizetype close = authority.indexOf(u']');
        if (close < 0) {
            return std::nullopt;
        }
        host = authority.left(close + 1);
        const QString after = authority.mid(close + 1);
        if (!after.isEmpty()) {
            if (after.at(0) != u':') {
                return std::nullopt;
            }
            port = after.mid(1);
            portGiven = true;
        }
        if (!matches(u"^[0-9a-fA-F:.]+\\z"_s, host.mid(1, host.size() - 2))) {
            return std::nullopt;
        }
    } else {
        const qsizetype colon = authority.lastIndexOf(u':');
        if (colon >= 0) {
            host = authority.left(colon);
            port = authority.mid(colon + 1);
            portGiven = true;
        }
        if (!matches(u"^[A-Za-z0-9.-]+\\z"_s, host)) {
            return std::nullopt;
        }
    }
    if (portGiven && port.isEmpty()) {
        return std::nullopt;
    }
    if (!port.isEmpty()) {
        if (port.size() > 5 || !matches(u"^\\d+\\z"_s, port)) {
            return std::nullopt;
        }
        // Without leading zeros, so 443 and 0443 cannot read as different.
        port = QString::number(port.toInt());
    }
    return Origin{scheme, host.toLower(),
                  port.isEmpty() ? (scheme == u"https"_s ? u"443"_s : u"80"_s) : port, rest};
}

/// A path of printable ASCII only, as the server writes its links (the file
/// name is percent-encoded). No fragment, no backslash.
bool isPlainPath(const QString& rest) {
    return rest.startsWith(u'/') && matches(u"^[\\x21-\\x7e]+\\z"_s, rest) &&
           !matches(u"[\\\\#\"<>`{}|^]"_s, rest);
}

/// `m1.<payload>.<signature>`, both parts base64url.
bool isMagnetToken(const QString& token) {
    return token.size() <= kMaxToken && matches(u"^m1\\.[A-Za-z0-9_-]+\\.[A-Za-z0-9_-]+\\z"_s, token);
}

/// The percent-encoded file name: never a dot segment, and never an encoded
/// dot, slash or backslash a client might decode into one.
bool isPlayFileName(const QString& name) {
    if (name.isEmpty() || name == u"."_s || name == u".."_s) {
        return false;
    }
    const QString lower = name.toLower();
    return !lower.contains(u"%2e"_s) && !lower.contains(u"%2f"_s) && !lower.contains(u"%5c"_s);
}

MagnetFile readFile(const QJsonValue& item, const QString& serverUrl) {
    const QString why = u"The magnet answer lists a file of the wrong shape."_s;
    if (!item.isObject()) {
        refuse(why);
    }
    const QJsonObject object = item.toObject();
    MagnetFile file;
    file.id = required(object, u"id"_s, QJsonValue::String, why).toString();
    if (!isPlainId(file.id, kMaxFileId)) {
        refuse(why);
    }
    file.name =
        displayText(required(object, u"name"_s, QJsonValue::String, why).toString(), kMaxName);
    if (file.name.isEmpty()) {
        refuse(why);
    }
    const auto playUrl = magnetPlayLinkOn(
        required(object, u"playUrl"_s, QJsonValue::String, why).toString(), serverUrl);
    if (!playUrl.has_value()) {
        refuse(u"The magnet answer has a play link of the wrong shape."_s);
    }
    file.playUrl = *playUrl;
    file.sizeBytes = wholeSize(object, u"sizeBytes"_s, why);
    file.season = smallCount(object, u"season"_s, kMaxSeason, why);
    file.episode = smallCount(object, u"episode"_s, kMaxEpisode, why);
    return file;
}

std::optional<MagnetIdentity> readIdentity(const QJsonObject& root) {
    const QString why = u"The magnet answer names a title of the wrong shape."_s;
    const auto value = field(root, u"identified"_s, QJsonValue::Object, why);
    if (!value.has_value()) {
        return std::nullopt;
    }
    const QJsonObject object = value->toObject();
    MagnetIdentity identity;
    identity.type = required(object, u"type"_s, QJsonValue::String, why).toString();
    if (identity.type != u"movie"_s && identity.type != u"series"_s) {
        refuse(why);
    }
    identity.id = required(object, u"id"_s, QJsonValue::String, why).toString();
    if (!matches(u"^tt\\d{1,10}\\z"_s, identity.id)) {
        refuse(why);
    }
    identity.name =
        displayText(required(object, u"name"_s, QJsonValue::String, why).toString(), kMaxTitleName);
    if (identity.name.isEmpty()) {
        refuse(why);
    }
    const auto year = field(object, u"year"_s, QJsonValue::String, why);
    if (year.has_value() && !year->toString().isEmpty()) {
        if (!matches(u"^\\d{4}\\z"_s, year->toString())) {
            refuse(why);
        }
        identity.year = year->toString();
    }
    // Artwork only from TMDB's own image host; another poster is left out rather than refused.
    const auto poster = field(object, u"poster"_s, QJsonValue::String, why);
    if (poster.has_value()) {
        const QString text = poster->toString();
        if (!text.isEmpty() && text.size() <= 300 && text.startsWith(kTmdbImagePrefix) &&
            !text.contains(u".."_s) &&
            matches(u"^[A-Za-z0-9/_.-]+\\z"_s, text.mid(kTmdbImagePrefix.size()))) {
            identity.poster = text;
        }
    }
    return identity;
}

MagnetRequest read(const QJsonValue& value, const QString& serverUrl) {
    if (!value.isObject()) {
        refuse(u"The magnet answer must be an object."_s);
    }
    const QJsonObject root = value.toObject();
    const QString why = u"The magnet answer has a field of the wrong shape."_s;
    MagnetRequest request;
    request.id = required(root, u"id"_s, QJsonValue::String, why).toString();
    if (!request.id.startsWith(u"mg_"_s) || !isPlainId(request.id.mid(3), kMaxId)) {
        refuse(why);
    }
    const QString state = required(root, u"state"_s, QJsonValue::String, why).toString();
    static const QList<std::pair<QString, MagnetState>> states{
        {u"ready"_s, MagnetState::Ready},
        {u"not_cached"_s, MagnetState::NotCached},
        {u"downloading"_s, MagnetState::Downloading},
        {u"no_video"_s, MagnetState::NoVideo},
        {u"too_large"_s, MagnetState::TooLarge},
        {u"failed"_s, MagnetState::Failed}};
    bool known = false;
    for (const auto& [name, kind] : states) {
        if (name == state) {
            request.state = kind;
            known = true;
        }
    }
    if (!known) {
        refuse(u"The magnet answer has an unknown state."_s);
    }
    const QString reasonWhy = u"The magnet answer has a reason of the wrong shape."_s;
    if (const auto reason = field(root, u"reason"_s, QJsonValue::String, reasonWhy)) {
        const QString text = reason->toString();
        if (!(!text.isEmpty() && text.size() <= kMaxReason && matches(u"^[a-z_]+\\z"_s, text))) {
            refuse(reasonWhy);
        }
        request.reason = text;
    }
    if (const auto name = field(root, u"name"_s, QJsonValue::String, why)) {
        request.name = displayText(name->toString(), kMaxName);
    }
    if (const auto progress = field(root, u"progress"_s, QJsonValue::Double, why)) {
        const double fraction = progress->toDouble();
        if (!std::isfinite(fraction) || fraction < 0 || fraction > 1) {
            refuse(why);
        }
        request.progress = fraction;
    }
    request.sizeBytes = wholeSize(root, u"sizeBytes"_s, why);
    request.identified = readIdentity(root);
    if (request.state != MagnetState::Ready) {
        return request;
    }
    const QJsonArray files =
        required(root, u"files"_s, QJsonValue::Array, u"A ready magnet answer has no files."_s)
            .toArray();
    if (files.isEmpty() || files.size() > kMaxFiles) {
        refuse(u"A ready magnet answer has no files, or too many."_s);
    }
    QSet<QString> ids;
    for (const QJsonValue& item : files) {
        const MagnetFile file = readFile(item, serverUrl);
        if (ids.contains(file.id)) {
            refuse(u"The magnet answer lists one file twice."_s);
        }
        ids.insert(file.id);
        request.files.append(file);
    }
    return request;
}

}  // namespace

QString magnetStateName(MagnetState state) {
    switch (state) {
    case MagnetState::Ready:
        return u"ready"_s;
    case MagnetState::NotCached:
        return u"not_cached"_s;
    case MagnetState::Downloading:
        return u"downloading"_s;
    case MagnetState::NoVideo:
        return u"no_video"_s;
    case MagnetState::TooLarge:
        return u"too_large"_s;
    case MagnetState::Failed:
        break;
    }
    return u"failed"_s;
}

std::optional<QString> magnetPlayLinkOn(const QString& url, const QString& serverUrl) {
    if (url.isEmpty() || url.size() > kMaxPlayUrl) {
        return std::nullopt;
    }
    const auto link = originOf(url);
    if (!link.has_value() || !isPlainPath(link->rest) || link->rest.contains(u'?')) {
        return std::nullopt;
    }
    const qsizetype at = link->rest.lastIndexOf(u"/play/"_s);
    if (at < 0) {
        return std::nullopt;
    }
    const QString tail = link->rest.mid(at);
    const QString segments = tail.mid(6);
    const qsizetype slash = segments.indexOf(u'/');
    if (slash < 0) {
        return std::nullopt;
    }
    const QString token = segments.left(slash);
    const QString name = segments.mid(slash + 1);
    if (!isMagnetToken(token) || name.contains(u'/') || !isPlayFileName(name)) {
        return std::nullopt;
    }
    const auto server = originOf(serverUrl);
    if (!server.has_value() || server->rest.contains(u'?') || server->rest.contains(u'#')) {
        return std::nullopt;
    }
    QString base = serverUrl;
    while (base.endsWith(u'/')) {
        base.chop(1);
    }
    return base + tail;
}

Result<MagnetRequest> readMagnet(const QJsonValue& value, const QString& serverUrl) {
    try {
        return read(value, serverUrl);
    } catch (const Refused& refused) {
        return std::unexpected(Error{ErrorKind::InvalidResponse, refused.why, 0});
    }
}

bool isMagnetId(const QString& id) {
    return id.startsWith(u"mg_"_s) && isPlainId(id.mid(3), kMaxId);
}

}  // namespace halo::core
