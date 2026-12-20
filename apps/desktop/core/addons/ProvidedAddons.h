#pragma once

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QSet>
#include <QString>

namespace halo::core::addons {

/// Add-ons another installed add-on already answers for, for Halo without an
/// account.
///
/// An add-on may list in its manifest the add-ons it asks on the viewer's
/// behalf: `providedAddons: [{id, transportUrlSha256}]`, the lowercase hex
/// SHA-256 of each one's manifest address (the address can carry the owner's
/// keys, so only its digest is published). The viewer's own copy of such an
/// add-on is then treated as signed-in Halo treats a personal copy of an
/// add-on for everyone (`providedGlobally`): left out of resolution, catalogs
/// and Home, still installed, and back in use once nothing in use provides it.
///
/// The rule matches `@halo/core`'s `addon/provided.ts` and the phone app's,
/// all held to `packages/core/test/vectors/provided-addons.json`:
/// - an add-on the viewer turned off provides nothing;
/// - only object entries whose `transportUrlSha256` is 64 hex characters
///   count, compared case-insensitively, and only the first
///   `kMaxProvidedEntries` are read;
/// - an add-on that itself lists provided add-ons is never left out;
/// - addresses are matched exactly as stored;
/// - each left-out add-on names the first provider in installed order.

inline constexpr qsizetype kMaxProvidedEntries = 100;

struct ProvidingCandidate {
    QString id;
    QString transportUrl;
    QJsonObject manifest;
    bool turnedOff = false;
};

/// The lowercased digests the manifest says it provides, well-formed entries only.
[[nodiscard]] QSet<QString> providedDigests(const QJsonObject& manifest);

/// Lowercase hex SHA-256 of the address's UTF-8 bytes.
[[nodiscard]] QString transportUrlDigest(const QString& transportUrl);

/// Each provided add-on's id, mapped to the id of the add-on that provides it.
[[nodiscard]] QHash<QString, QString> providedAddons(const QList<ProvidingCandidate>& addons);

}  // namespace halo::core::addons
