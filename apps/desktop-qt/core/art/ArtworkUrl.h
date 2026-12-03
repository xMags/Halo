#pragma once

#include <QString>

namespace halo::core {

/// The URL to draw a card-sized piece of art from. TMDB serves every image
/// at named widths, and some add-ons hand out the `original` upload: often
/// 2000 x 3000 and several megabytes, which also scales down badly. Such a
/// URL is answered with its `width`-pixel copy (500 covers a card of up to
/// 250 px at twice the pixel density). Any other URL, including a TMDB size
/// already chosen, is returned as given.
[[nodiscard]] QString cardArtworkUrl(const QString& url, int width = 500);

/// Stremio's own poster for an IMDb title: what a card falls back on when an
/// add-on's poster link is dead or mangled. Empty for an id that is not a
/// bare IMDb id (`tt` and digits), since metahub knows no other kind.
[[nodiscard]] QString metahubPosterUrl(const QString& id);

/// Stremio's logo for an IMDb title; empty for any other id.
[[nodiscard]] QString metahubLogoUrl(const QString& id);

}  // namespace halo::core
