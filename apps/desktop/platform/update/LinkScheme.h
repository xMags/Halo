#pragma once

#include <QString>

namespace halo::platform {

/// Where the person's own link handlers are registered on Windows.
[[nodiscard]] QString userLinkHandlers();

/// Makes `halo:` links start `executable`, for the person signed in to this
/// PC: it is started with `--link=<the link>`. Written only when it changed.
/// Nothing on systems other than Windows. `handlers` names another registry
/// folder, for a test.
void registerLinkScheme(const QString& executable, const QString& handlers = userLinkHandlers());

/// Takes the registration away, as the app is uninstalled.
void removeLinkScheme(const QString& handlers = userLinkHandlers());

}  // namespace halo::platform
