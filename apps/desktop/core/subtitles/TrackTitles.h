#pragma once

#include <QString>

namespace halo::core {

/// A track's title as a menu shows it: without the release site that tagged
/// it. Release groups stamp their site's address into every track's title
/// ("www.example.de - [DD+5.1 ATMOS - 640Kbps]"); the address, the
/// separators left beside it and brackets around all that remains are
/// removed ("DD+5.1 ATMOS - 640Kbps"). A title that was only an address comes
/// back empty, so the menu falls back to the track's language.
[[nodiscard]] QString cleanTrackTitle(const QString& title);

}  // namespace halo::core
