#pragma once

#include "downloads/DataProtector.h"

#include <memory>

namespace halo::platform {

/// The protector of this platform, or none where the platform offers no way
/// to seal a secret for the current user (the download engine then cannot
/// keep a request across a restart and refuses to start downloads).
[[nodiscard]] std::unique_ptr<core::downloads::DataProtector> createDataProtector();

}  // namespace halo::platform
