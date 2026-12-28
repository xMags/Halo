#pragma once

#include <QString>

#include <optional>

namespace halo::core {

/// A `halo:` link, as another app on this device hands one over:
///
///   halo://open/<type>/<id>
///       the title page
///   halo://play/<type>/<id>?video=<video id>&file=<file id>
///       the title page and the video's sources, and the source that serves
///       the named file plays by itself
///
/// `type` is `movie` or `series`; the ids are the add-ons' own. A film needs
/// no `video`. Anyone can write a link, so it only ever names a title, a
/// video and a file: it carries no address, adds no add-on and signs nobody in.
struct HaloLink {
    enum class Action { Open, Play };

    Action action = Action::Open;
    QString type;
    QString metaId;
    /// The film or episode to play; empty for `Open`.
    QString videoId;
    /// The file asked for; empty leaves the choice of source to the viewer.
    QString fileId;

    friend bool operator==(const HaloLink&, const HaloLink&) = default;
};

/// The longest link read; anything longer is no link of ours.
inline constexpr qsizetype kLongestHaloLink = 1024;

/// Reads a link; nothing for text that is not one, or names what Halo does
/// not know.
[[nodiscard]] std::optional<HaloLink> readHaloLink(const QString& text);

/// Whether the source at `sourceUrl` serves the file `fileId`: the file's id
/// is one whole part of the address's path.
[[nodiscard]] bool servesFile(const QString& sourceUrl, const QString& fileId);

}  // namespace halo::core
