#include "addons/ProvidedAddons.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonValue>

#include <algorithm>
#include <utility>

namespace halo::core::addons {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

bool isDigest(const QString& value) {
    if (value.size() != 64) {
        return false;
    }
    for (const QChar c : value) {
        const bool hex = (c >= u'0' && c <= u'9') || (c >= u'a' && c <= u'f');
        if (!hex) {
            return false;
        }
    }
    return true;
}

}  // namespace

QSet<QString> providedDigests(const QJsonObject& manifest) {
    QSet<QString> digests;
    const QJsonValue list = manifest.value(u"providedAddons"_s);
    if (!list.isArray()) {
        return digests;
    }
    const QJsonArray items = list.toArray();
    const qsizetype count = std::min(items.size(), kMaxProvidedEntries);
    for (qsizetype i = 0; i < count; ++i) {
        const QJsonValue digest = items.at(i).toObject().value(u"transportUrlSha256"_s);
        if (!digest.isString()) {
            continue;
        }
        const QString lower = digest.toString().toLower();
        if (isDigest(lower)) {
            digests.insert(lower);
        }
    }
    return digests;
}

QString transportUrlDigest(const QString& transportUrl) {
    return QString::fromLatin1(
        QCryptographicHash::hash(transportUrl.toUtf8(), QCryptographicHash::Sha256).toHex());
}

QHash<QString, QString> providedAddons(const QList<ProvidingCandidate>& addons) {
    struct Provider {
        QString id;
        QSet<QString> digests;
    };
    QList<Provider> providers;
    for (const ProvidingCandidate& addon : addons) {
        if (addon.turnedOff) {
            continue;
        }
        QSet<QString> digests = providedDigests(addon.manifest);
        if (!digests.isEmpty()) {
            providers.append(Provider{addon.id, std::move(digests)});
        }
    }
    QHash<QString, QString> provided;
    if (providers.isEmpty()) {
        return provided;
    }
    for (const ProvidingCandidate& addon : addons) {
        if (!providedDigests(addon.manifest).isEmpty()) {
            continue;
        }
        const QString digest = transportUrlDigest(addon.transportUrl);
        for (const Provider& provider : std::as_const(providers)) {
            if (provider.id != addon.id && provider.digests.contains(digest)) {
                provided.insert(addon.id, provider.id);
                break;
            }
        }
    }
    return provided;
}

}  // namespace halo::core::addons
