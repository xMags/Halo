#pragma once

#include <QString>

namespace halo::core {

/// The URL to draw a card's art from when the card is `width` device pixels
/// wide. TMDB serves every image at named widths, and Stremio's metahub its
/// posters in three; add-ons hand out whichever they like: a 300 px poster
/// that a large card stretches soft, or the `original` upload, often 2000 x
/// 3000 and several megabytes. Such a URL is answered with the smallest copy
/// at least `width` wide (the largest there is, when none is). Any other URL,
/// and any other kind of TMDB size (`w276_and_h350_face`), is returned as given.
[[nodiscard]] QString cardArtworkUrl(const QString& url, int width = 500);

/// Stremio's own poster for an IMDb title: what a card falls back on when an
/// add-on's poster link is dead or mangled. Empty for an id that is not a
/// bare IMDb id (`tt` and digits), since metahub knows no other kind.
[[nodiscard]] QString metahubPosterUrl(const QString& id);

/// The URL to draw a title's logo from. A TMDB add-on hands out the logo's
/// `original` upload, which can be over 14000 px wide and 12 MB: too large to
/// judge or draw, so the logo would fall back to the name. Such a URL is
/// answered with TMDB's 780 px wide copy, which a hero logo (at most 380
/// logical pixels wide) draws sharply up to 200% scaling. Any other URL is
/// returned as given.
[[nodiscard]] QString logoArtworkUrl(const QString& url);

/// Stremio's logo for an IMDb title; empty for any other id.
[[nodiscard]] QString metahubLogoUrl(const QString& id);

}  // namespace halo::core
