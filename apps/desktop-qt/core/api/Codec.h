#pragma once

#include "api/Types.h"
#include "error/Error.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QList>

namespace halo::core {

/// Reads the server's answers into DTOs, and writes DTOs the way the server
/// expects them. A field the contract promises that is missing or of the
/// wrong type makes the whole answer an `InvalidResponse`; optional fields
/// that are of the wrong type are left out, as the TypeScript client does.

[[nodiscard]] Result<AuthConfig> readAuthConfig(const QJsonObject& object);
[[nodiscard]] Result<LocalSessionToken> readLocalSessionToken(const QJsonObject& object);
[[nodiscard]] Result<Me> readMe(const QJsonObject& object);

[[nodiscard]] Result<AddonEntry> readAddonEntry(const QJsonValue& value);
[[nodiscard]] Result<QList<AddonEntry>> readAddonEntries(const QJsonArray& array);
[[nodiscard]] Result<AddonsResponse> readAddons(const QJsonObject& object);

[[nodiscard]] Result<LibraryItem> readLibraryItem(const QJsonValue& value);
[[nodiscard]] Result<QList<LibraryItem>> readLibrary(const QJsonArray& array);
[[nodiscard]] QJsonObject writeLibraryItem(const LibraryItem& item);

[[nodiscard]] Result<WatchState> readWatchState(const QJsonValue& value);
[[nodiscard]] Result<QList<WatchState>> readWatchStates(const QJsonArray& array);
[[nodiscard]] QJsonObject writeWatchState(const WatchState& state);

[[nodiscard]] Result<SettingsPayload> readSettings(const QJsonObject& object);

}  // namespace halo::core
