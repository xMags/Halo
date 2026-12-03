#pragma once

#include "downloads/DataProtector.h"

#include <memory>

namespace halo::platform {

/// The protector of this platform: DPAPI on Windows; elsewhere the Secret
/// Service through `KeyringProtector`, which keeps requests in memory when
/// there is no keyring (downloads then do not resume after a restart).
[[nodiscard]] std::unique_ptr<core::downloads::DataProtector> createDataProtector();

}  // namespace halo::platform
