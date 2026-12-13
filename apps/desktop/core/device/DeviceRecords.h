#pragma once

#include "api/Types.h"

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

namespace halo::core::device {

/// Validation and newest-wins merging for the synced records, mirroring the
/// API server's request checks and upserts exactly. The device backend
/// applies them so that what it keeps is always something the server would
/// accept: when someone using Halo without an account signs in, their
/// records move into the account, and a row the server refuses would hold
/// that move back.
///
/// The same rules as `packages/core/src/device/records.ts`. Each `...Problem`
/// answers why the value is refused, or an empty string.

/// The most add-ons a list may hold, as on the server.
inline constexpr qsizetype kMaxAddons = 50;

[[nodiscard]] QString addonUrlsProblem(const QStringList& urls);
[[nodiscard]] QString libraryItemProblem(const LibraryItem& item);
[[nodiscard]] QString watchStateProblem(const WatchState& state);
/// Known settings are checked; unknown ones pass, as on the server, so a
/// newer client's settings survive.
[[nodiscard]] QString settingsProblem(const QJsonObject& value, qint64 updatedAt);

/// Applies incoming library rows over stored ones by id: a strictly newer
/// `updatedAt` wins and a tie keeps the stored row. A row's type is fixed by
/// its first write. Removals are tombstones, never deletions. Stored rows
/// keep their place; new ones follow in the order they came.
[[nodiscard]] QList<LibraryItem> mergeLibrary(const QList<LibraryItem>& stored,
                                              const QList<LibraryItem>& incoming);

/// The same rule by video id; a winning row replaces the stored one whole.
[[nodiscard]] QList<WatchState> mergeWatchStates(const QList<WatchState>& stored,
                                                 const QList<WatchState>& incoming);

/// What a history read returns: everything but removal tombstones.
[[nodiscard]] QList<WatchState> liveWatchStates(const QList<WatchState>& states);

}  // namespace halo::core::device
