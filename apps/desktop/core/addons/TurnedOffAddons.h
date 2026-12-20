#pragma once

#include <QJsonObject>
#include <QJsonValue>
#include <QLatin1StringView>
#include <QSet>
#include <QString>

namespace halo::core::addons {

/// Add-ons the viewer turned off for themselves.
///
/// Off means Halo does not use the add-on for them at all: no catalogs,
/// title pages, streams or subtitles from it. The ids are entry ids, of
/// add-ons for everyone and of the viewer's own, kept in their synced
/// settings under `kDisabledAddonsKey`. The server leaves out the add-ons for
/// everyone itself; this app leaves out the ones it asks itself.
///
/// Cinemeta and OpenSubtitles are always on: Halo needs them to show titles
/// and subtitles at all. They are matched by manifest id, the same two the
/// server and the phone app keep on.

inline constexpr QLatin1StringView kDisabledAddonsKey{"disabledAddons"};
/// As many ids as the server accepts.
inline constexpr qsizetype kMaxDisabledAddons = 200;

/// Whether the viewer may not turn off the add-on with this manifest.
[[nodiscard]] bool isAlwaysOn(const QJsonObject& manifest);

/// The ids in the synced `settings`; values of another type are skipped.
[[nodiscard]] QSet<QString> disabledAddonIds(const QJsonObject& settings);

/// Whether `disabled` turns off the add-on with entry id `id` and this manifest.
[[nodiscard]] bool isTurnedOff(const QString& id, const QJsonObject& manifest,
                               const QSet<QString>& disabled);

/// The value to save under `kDisabledAddonsKey` once `addonId` is turned off
/// (`disabled`) or back on: the list, newest last and at most
/// `kMaxDisabledAddons` long, or `null` (which clears the key) when empty.
[[nodiscard]] QJsonValue disabledAddonsWith(const QJsonObject& settings, const QString& addonId,
                                            bool disabled);

}  // namespace halo::core::addons
