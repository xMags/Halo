#pragma once

#include "api/Types.h"

#include <QString>

namespace halo::core {

/// The username with its first letter raised, as the account card shows it.
[[nodiscard]] QString accountDisplayName(const QString& username);

/// The mono caption under the account name. A server that has tiers reports
/// the account's, which then says it all (`PREMIUM`); without one the caption
/// names the account kind and whether it administers this server.
[[nodiscard]] QString accountLabel(const Me* me);

}  // namespace halo::core
