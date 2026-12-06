#pragma once

#include "api/HaloClient.h"
#include "async/Reply.h"
#include "device/DeviceBackend.h"

#include <QList>
#include <QString>

#include <functional>

namespace halo::core::device {

/// Moving the data of Halo without an account into the account someone
/// signs in to: library and watch history merge with the account's (newest
/// change wins, the server's rule), the add-ons added on this PC join the
/// account's list, and this PC's settings are used when the account has
/// none yet. Every step is safe to repeat, so a move that failed partway
/// simply runs again.
///
/// The same rules as the retired desktop app's `mergeIntoAccount.ts`.

/// Rows per request, so a long history is not one huge body.
inline constexpr qsizetype kMoveChunkSize = 500;

struct AddonMove {
    QString transportUrl;
    QString name;
    bool hideCatalogs = false;
};

struct MoveResult {
    /// Add-ons the account refused because their manifest did not load. The
    /// PC keeps them (their URL can carry a configuration or a debrid key,
    /// and the PC holds the only copy), so a later move tries them again.
    QList<AddonMove> failedAddons;
};

/// The add-ons to add to the account: the ones added on this PC, in their
/// order, minus the built-in ones (every account has those itself) and minus
/// any the account already has in its own list.
[[nodiscard]] QList<AddonMove> addonsToMove(const QList<AddonEntry>& device,
                                            const QList<AddonEntry>& accountOwn);

/// Settings are one document, saved whole and newest-wins, so this PC's copy
/// would overwrite anything tuned on another device: it is used only when
/// the account has never saved any.
[[nodiscard]] bool shouldMoveSettings(const SettingsPayload& device, const SettingsPayload& account);

/// Sends this PC's library, watch history (removals included, so they
/// outlast the account's older copies), settings and add-ons to the account.
/// Fails when the account cannot be reached or refuses something other than
/// an add-on; the caller keeps the PC's data and tries again. An add-on whose
/// manifest the account cannot load is skipped and reported instead, so one
/// dead add-on cannot hold everything else back. `stillCurrent` is asked
/// between steps: once it says no, the move stops (`Cancelled`), so nothing
/// more goes to an account that is no longer the one signed in.
void moveRecordsIntoAccount(const DeviceBackend& device, HaloClient& account,
                            std::function<bool()> stillCurrent, Reply<MoveResult> reply);

}  // namespace halo::core::device
