#include "addons/AddonNormalize.h"

#include "rules/ActionEntries.h"

#include <QRegularExpression>
#include <QUrl>

#include <cmath>

namespace halo::core::addons {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

constexpr qsizetype kMaxResults = 500;
constexpr qsizetype kMaxUrlLength = 16'384;
constexpr qsizetype kMaxLabelLength = 4'096;
constexpr qsizetype kMaxFilenameLength = 1'024;
constexpr qsizetype kMaxBingeGroupLength = 512;
constexpr qsizetype kMaxHashLength = 128;
constexpr qsizetype kMaxSubtitleIdLength = 512;
constexpr qsizetype kMaxLanguageLength = 64;
constexpr qsizetype kMaxHeaders = 64;
constexpr qsizetype kMaxHeaderNameLength = 128;
constexpr qsizetype kMaxHeaderValueLength = 4'096;
constexpr qsizetype kMaxAddonNameLength = 80;
constexpr qsizetype kMaxCast = 40;
constexpr qsizetype kMaxCastText = 200;
constexpr qsizetype kMaxPhotoUrl = 1'000;
/// The largest whole number a JSON number carries exactly.
constexpr double kMaxSafeInteger = 9007199254740991.0;

/// A JavaScript string's length, in UTF-16 code units: QString's own unit,
/// so the bounds match the TypeScript rules exactly.
qsizetype jsLength(const QString& text) {
    return text.size();
}

std::optional<QString> validHttpUrl(const QJsonValue& value, bool httpsOnly = false,
                                    qsizetype maxLength = kMaxUrlLength) {
    if (!value.isString()) {
        return std::nullopt;
    }
    const QString text = value.toString();
    if (text.isEmpty() || jsLength(text) > maxLength) {
        return std::nullopt;
    }
    const QUrl url(text, QUrl::TolerantMode);
    if (!url.isValid() || url.host().isEmpty()) {
        return std::nullopt;
    }
    const QString scheme = url.scheme();
    const bool allowed = httpsOnly ? scheme == u"https"_s
                                   : (scheme == u"http"_s || scheme == u"https"_s);
    return allowed ? std::optional<QString>(text) : std::nullopt;
}

/// `object[key]` copied into `out` when it is a string no longer than `max`.
void copyBoundedString(const QJsonObject& object, const QString& key, qsizetype max,
                       QJsonObject& out) {
    const QJsonValue value = object.value(key);
    if (value.isString() && jsLength(value.toString()) <= max) {
        out.insert(key, value);
    }
}

std::optional<QString> requiredString(const QJsonValue& value, qsizetype max) {
    if (!value.isString()) {
        return std::nullopt;
    }
    const QString text = value.toString();
    return !text.isEmpty() && jsLength(text) <= max ? std::optional<QString>(text) : std::nullopt;
}

std::optional<double> positiveSafeInteger(const QJsonValue& value) {
    if (!value.isDouble()) {
        return std::nullopt;
    }
    const double number = value.toDouble();
    if (!std::isfinite(number) || std::trunc(number) != number || number <= 0.0 ||
        number > kMaxSafeInteger) {
        return std::nullopt;
    }
    return number;
}

bool hasLineBreakOrNul(const QString& text) {
    return text.contains(u'\r') || text.contains(u'\n') || text.contains(QChar(u'\0'));
}

std::optional<QJsonObject> normalizeHeaderMap(const QJsonValue& value) {
    if (!value.isObject()) {
        return std::nullopt;
    }
    const QJsonObject source = value.toObject();
    QJsonObject result;
    qsizetype seen = 0;
    // QJsonObject keeps its keys sorted, where JavaScript keeps insertion
    // order: which 64 survive a map larger than that can differ, and no real
    // add-on sends that many.
    for (auto it = source.begin(); it != source.end() && seen < kMaxHeaders; ++it, ++seen) {
        const QString name = it.key();
        if (name.isEmpty() || jsLength(name) > kMaxHeaderNameLength || hasLineBreakOrNul(name)) {
            continue;
        }
        if (!it.value().isString()) {
            continue;
        }
        const QString headerValue = it.value().toString();
        if (jsLength(headerValue) > kMaxHeaderValueLength || hasLineBreakOrNul(headerValue)) {
            continue;
        }
        result.insert(name, headerValue);
    }
    return result.isEmpty() ? std::nullopt : std::optional<QJsonObject>(result);
}

std::optional<QJsonObject> normalizeProxyHeaders(const QJsonValue& value) {
    if (!value.isObject()) {
        return std::nullopt;
    }
    const QJsonObject source = value.toObject();
    QJsonObject result;
    if (const auto request = normalizeHeaderMap(source.value(u"request"_s))) {
        result.insert(u"request"_s, *request);
    }
    if (const auto response = normalizeHeaderMap(source.value(u"response"_s))) {
        result.insert(u"response"_s, *response);
    }
    return result.isEmpty() ? std::nullopt : std::optional<QJsonObject>(result);
}

std::optional<QJsonObject> normalizeBehaviorHints(const QJsonValue& value) {
    if (!value.isObject()) {
        return std::nullopt;
    }
    const QJsonObject source = value.toObject();
    QJsonObject result;
    if (source.value(u"notWebReady"_s).isBool()) {
        result.insert(u"notWebReady"_s, source.value(u"notWebReady"_s));
    }
    copyBoundedString(source, u"bingeGroup"_s, kMaxBingeGroupLength, result);
    if (const auto proxyHeaders = normalizeProxyHeaders(source.value(u"proxyHeaders"_s))) {
        result.insert(u"proxyHeaders"_s, *proxyHeaders);
    }
    copyBoundedString(source, u"filename"_s, kMaxFilenameLength, result);
    if (const auto videoSize = positiveSafeInteger(source.value(u"videoSize"_s))) {
        result.insert(u"videoSize"_s, *videoSize);
    }
    copyBoundedString(source, u"videoHash"_s, kMaxHashLength, result);
    return result.isEmpty() ? std::nullopt : std::optional<QJsonObject>(result);
}

QJsonArray normalizeSubtitleList(const QJsonArray& values) {
    QJsonArray result;
    qsizetype index = 0;
    for (const QJsonValue& value : values) {
        if (index++ >= kMaxResults) {
            break;
        }
        if (!value.isObject()) {
            continue;
        }
        const QJsonObject entry = value.toObject();
        const auto id = requiredString(entry.value(u"id"_s), kMaxSubtitleIdLength);
        const auto url = validHttpUrl(entry.value(u"url"_s));
        const auto lang = requiredString(entry.value(u"lang"_s), kMaxLanguageLength);
        if (id && url && lang) {
            result.append(QJsonObject{{u"id"_s, *id}, {u"url"_s, *url}, {u"lang"_s, *lang}});
        }
    }
    return result;
}

std::optional<QJsonObject> normalizeStream(const QJsonValue& value) {
    if (!value.isObject()) {
        return std::nullopt;
    }
    const QJsonObject source = value.toObject();
    const auto url = validHttpUrl(source.value(u"url"_s));
    if (!url || source.value(u"infoHash"_s).isString()) {
        return std::nullopt;
    }
    QJsonObject stream{{u"url"_s, *url}};
    copyBoundedString(source, u"name"_s, kMaxLabelLength, stream);
    copyBoundedString(source, u"title"_s, kMaxLabelLength, stream);
    copyBoundedString(source, u"description"_s, kMaxLabelLength, stream);
    if (source.value(u"subtitles"_s).isArray()) {
        stream.insert(u"subtitles"_s,
                      normalizeSubtitleList(source.value(u"subtitles"_s).toArray()));
    }
    if (const auto hints = normalizeBehaviorHints(source.value(u"behaviorHints"_s))) {
        stream.insert(u"behaviorHints"_s, *hints);
    }
    return stream;
}

std::optional<QString> stringField(const QJsonObject& object, const QString& key) {
    const QJsonValue value = object.value(key);
    return value.isString() ? std::optional<QString>(value.toString()) : std::nullopt;
}

std::optional<QString> boundedText(const QJsonValue& value) {
    if (!value.isString()) {
        return std::nullopt;
    }
    const QString text = value.toString().trimmed();
    return !text.isEmpty() && jsLength(text) <= kMaxCastText ? std::optional<QString>(text)
                                                              : std::nullopt;
}

}  // namespace

QString safeAddonName(const QJsonValue& name) {
    if (!name.isString()) {
        return u"Addon"_s;
    }
    static const QRegularExpression control(u"[\\x{0000}-\\x{001f}\\x{007f}]"_s);
    static const QRegularExpression spaces(u"\\s+"_s,
                                           QRegularExpression::UseUnicodePropertiesOption);
    static const QRegularExpression unsafe(u"https?://|[/\\\\]|[A-Za-z0-9_-]{32,}"_s,
                                           QRegularExpression::CaseInsensitiveOption);
    QString cleaned = name.toString();
    cleaned.replace(control, u" "_s);
    cleaned.replace(spaces, u" "_s);
    cleaned = cleaned.trimmed();
    if (unsafe.match(cleaned).hasMatch()) {
        return u"Addon"_s;
    }
    cleaned.truncate(kMaxAddonNameLength);
    return cleaned.isEmpty() ? u"Addon"_s : cleaned;
}

std::optional<QJsonArray> normalizeStreams(const QJsonValue& answer) {
    if (!answer.isObject() || !answer.toObject().value(u"streams"_s).isArray()) {
        return std::nullopt;
    }
    QJsonArray streams;
    qsizetype index = 0;
    for (const QJsonValue& entry : answer.toObject().value(u"streams"_s).toArray()) {
        if (index++ >= kMaxResults) {
            break;
        }
        const auto stream = normalizeStream(entry);
        if (!stream) {
            continue;
        }
        // A stream that would act (delete files, clear a list) is no video.
        if (isActionStream(stringField(*stream, u"url"_s), stringField(*stream, u"name"_s),
                           stringField(*stream, u"title"_s),
                           stringField(*stream, u"description"_s))) {
            continue;
        }
        streams.append(*stream);
    }
    return streams;
}

std::optional<QJsonArray> normalizeSubtitles(const QJsonValue& answer) {
    if (!answer.isObject() || !answer.toObject().value(u"subtitles"_s).isArray()) {
        return std::nullopt;
    }
    return normalizeSubtitleList(answer.toObject().value(u"subtitles"_s).toArray());
}

std::optional<QJsonArray> sanitizeCast(const QJsonValue& cast) {
    if (!cast.isArray()) {
        return std::nullopt;
    }
    QJsonArray people;
    bool anyPhoto = false;
    for (const QJsonValue& value : cast.toArray()) {
        if (people.size() >= kMaxCast) {
            break;
        }
        if (!value.isObject()) {
            continue;
        }
        const QJsonObject entry = value.toObject();
        const auto name = boundedText(entry.value(u"name"_s));
        if (!name) {
            continue;
        }
        QJsonObject person{{u"name"_s, *name}};
        if (const auto part = boundedText(entry.value(u"character"_s))) {
            person.insert(u"character"_s, *part);
        }
        if (const auto photo = validHttpUrl(entry.value(u"photo"_s), true, kMaxPhotoUrl)) {
            person.insert(u"photo"_s, *photo);
            anyPhoto = true;
        }
        // The TMDB add-on sends its person id as `id`; a server that
        // sanitized the cast already sends `tmdbId`, which wins.
        auto personId = positiveSafeInteger(entry.value(u"tmdbId"_s));
        if (!personId) {
            personId = positiveSafeInteger(entry.value(u"id"_s));
        }
        if (personId) {
            person.insert(u"tmdbId"_s, *personId);
        }
        people.append(person);
    }
    return anyPhoto ? std::optional<QJsonArray>(people) : std::nullopt;
}

QJsonObject addonError(const QString& addonId, const QJsonValue& addonName, AddonFailure failure,
                       int httpStatus) {
    QJsonObject error{{u"id"_s, addonId}, {u"name"_s, safeAddonName(addonName)}};
    switch (failure) {
    case AddonFailure::Timeout:
        error.insert(u"code"_s, u"timeout"_s);
        error.insert(u"message"_s, u"Addon timed out."_s);
        break;
    case AddonFailure::UpstreamHttp:
        error.insert(u"code"_s, u"upstream_http"_s);
        if (httpStatus >= 100 && httpStatus <= 599) {
            error.insert(u"status"_s, httpStatus);
            error.insert(u"message"_s, u"Addon returned HTTP %1."_s.arg(httpStatus));
        } else {
            error.insert(u"message"_s, u"Addon returned an HTTP error."_s);
        }
        break;
    case AddonFailure::InvalidResponse:
        error.insert(u"code"_s, u"invalid_response"_s);
        error.insert(u"message"_s, u"Addon returned an invalid response."_s);
        break;
    case AddonFailure::Unavailable:
        error.insert(u"code"_s, u"unavailable"_s);
        error.insert(u"message"_s, u"Addon is unavailable."_s);
        break;
    }
    return error;
}

}  // namespace halo::core::addons
