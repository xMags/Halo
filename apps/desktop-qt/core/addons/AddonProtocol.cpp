#include "addons/AddonProtocol.h"

#include <QJsonArray>
#include <QJsonValue>

namespace halo::core::addons {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

/// JavaScript's `encodeURIComponent`: everything but letters, digits and
/// `-_.!~*'()` is percent-encoded.
QByteArray encodeComponent(const QString& text) {
    return QUrl::toPercentEncoding(text, QByteArrayLiteral("!~*'()"));
}

bool isStringArray(const QJsonValue& value) {
    if (!value.isArray()) {
        return false;
    }
    for (const QJsonValue& entry : value.toArray()) {
        if (!entry.isString()) {
            return false;
        }
    }
    return true;
}

bool nonEmptyString(const QJsonValue& value) {
    return value.isString() && !value.toString().isEmpty();
}

bool containsString(const QJsonArray& values, const QString& wanted) {
    for (const QJsonValue& value : values) {
        if (value.isString() && value.toString() == wanted) {
            return true;
        }
    }
    return false;
}

/// No id, or no prefixes, or the id starts with one of them. A `prefixes`
/// that is not an array counts as none, as JavaScript's optional chaining
/// would let it through only when absent; a malformed value is treated the
/// same way rather than refusing every id.
bool matchesPrefixes(const QString& id, const QJsonValue& prefixes) {
    if (id.isEmpty() || !prefixes.isArray()) {
        return true;
    }
    for (const QJsonValue& prefix : prefixes.toArray()) {
        if (prefix.isString() && id.startsWith(prefix.toString())) {
            return true;
        }
    }
    return false;
}

}  // namespace

QString transportBase(const QString& transportUrl) {
    QString base = transportUrl;
    if (base.endsWith(u"/manifest.json"_s)) {
        base.chop(static_cast<qsizetype>(QStringLiteral("/manifest.json").size()));
    }
    if (base.endsWith(u'/')) {
        base.chop(1);
    }
    return base;
}

QUrl manifestUrl(const QString& transportUrl) {
    return QUrl(transportBase(transportUrl) + u"/manifest.json"_s);
}

QUrl resourceUrl(const QString& transportUrl, const QString& resource, const QString& type,
                 const QString& id, const QList<QPair<QString, QString>>& extra) {
    QByteArray target = transportBase(transportUrl).toUtf8() + '/' + resource.toUtf8() + '/' +
                        encodeComponent(type) + '/' + encodeComponent(id);
    if (!extra.isEmpty()) {
        QByteArray encoded;
        for (const auto& [key, value] : extra) {
            if (!encoded.isEmpty()) {
                encoded += '&';
            }
            encoded += encodeComponent(key) + '=' + encodeComponent(value);
        }
        target += '/' + encoded;
    }
    target += ".json";
    return QUrl::fromEncoded(target);
}

bool supportsResource(const QJsonObject& manifest, const QString& resource, const QString& type,
                      const QString& id) {
    const QJsonArray types = manifest.value(u"types"_s).toArray();
    const QJsonValue manifestPrefixes = manifest.value(u"idPrefixes"_s);
    for (const QJsonValue& entry : manifest.value(u"resources"_s).toArray()) {
        if (entry.isString()) {
            if (entry.toString() == resource && containsString(types, type) &&
                matchesPrefixes(id, manifestPrefixes)) {
                return true;
            }
            continue;
        }
        if (!entry.isObject()) {
            continue;
        }
        const QJsonObject object = entry.toObject();
        if (object.value(u"name"_s).toString() != resource ||
            !containsString(object.value(u"types"_s).toArray(), type)) {
            continue;
        }
        const QJsonValue own = object.value(u"idPrefixes"_s);
        if (matchesPrefixes(id, own.isUndefined() || own.isNull() ? manifestPrefixes : own)) {
            return true;
        }
    }
    return false;
}

bool isValidManifest(const QJsonObject& manifest) {
    if (!nonEmptyString(manifest.value(u"id"_s)) || !manifest.value(u"version"_s).isString() ||
        !nonEmptyString(manifest.value(u"name"_s))) {
        return false;
    }
    if (!isStringArray(manifest.value(u"types"_s))) {
        return false;
    }
    const QJsonValue resources = manifest.value(u"resources"_s);
    if (!resources.isArray()) {
        return false;
    }
    for (const QJsonValue& entry : resources.toArray()) {
        if (!entry.isString() && !(entry.isObject() && entry.toObject().value(u"name"_s).isString())) {
            return false;
        }
    }
    const QJsonValue catalogs = manifest.value(u"catalogs"_s);
    if (!catalogs.isArray()) {
        return false;
    }
    for (const QJsonValue& entry : catalogs.toArray()) {
        const QJsonObject catalog = entry.toObject();
        if (!entry.isObject() || !catalog.value(u"type"_s).isString() ||
            !catalog.value(u"id"_s).isString()) {
            return false;
        }
    }
    return true;
}

bool isHttpUrl(const QString& text) {
    // Tolerant, as a browser's URL parser is: configured add-on URLs carry
    // characters such as `|` unencoded.
    const QUrl url(text, QUrl::TolerantMode);
    if (!url.isValid()) {
        return false;
    }
    const QString scheme = url.scheme();
    return (scheme == u"http"_s || scheme == u"https"_s) && !url.host().isEmpty();
}

QString configureUrl(const QString& transportUrl, const QJsonObject& manifest) {
    static const QString kManifest = u"/manifest.json"_s;
    const bool configurable =
        manifest.value(u"behaviorHints"_s).toObject().value(u"configurable"_s).toBool(false);
    if (!configurable || !isHttpUrl(transportUrl) || !transportUrl.endsWith(kManifest)) {
        return {};
    }
    return transportUrl.left(transportUrl.size() - kManifest.size()) + u"/configure"_s;
}

QString addonLinkFromPaste(const QString& text) {
    static const QString kInstall = u"stremio://"_s;
    const QString trimmed = text.trimmed();
    if (trimmed.startsWith(kInstall, Qt::CaseInsensitive)) {
        return u"https://"_s + trimmed.mid(kInstall.size());
    }
    return trimmed;
}

}  // namespace halo::core::addons
