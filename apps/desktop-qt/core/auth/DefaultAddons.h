#pragma once

#include <QStringList>

namespace halo::core {

/// Add-ons installed on an account's first sign-in so the app works before
/// anything is added: Cinemeta for catalogs and metadata, OpenSubtitles for
/// subtitles (both the official Stremio-operated instances), and The Movie
/// Database add-on for TMDB's catalogs and pictured cast, as ElfHosted's
/// unconfigured public instance: a configured URL carries its owner's
/// settings and keys, so one must never be built in.
[[nodiscard]] QStringList defaultAddonUrls();

}  // namespace halo::core
