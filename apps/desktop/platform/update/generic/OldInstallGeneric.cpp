#include "update/OldAppData.h"
#include "update/OldInstall.h"

namespace halo::platform {

OldAppLocations oldAppLocations() {
    return {};
}

/// The retired app was only ever installed on Windows.
std::optional<OldInstall> findOldInstall() {
    return std::nullopt;
}

core::Result<void> startUninstaller(const OldInstall& /*install*/) {
    return std::unexpected(core::Error{core::ErrorKind::Unsupported,
                                       QStringLiteral("the old app exists only on Windows")});
}

}  // namespace halo::platform
