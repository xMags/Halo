#pragma once

#include <QString>
#include <QStringList>

namespace halo::core {

/// What the player may be given to open.
enum class PlayableSource {
    /// An http or https address with a host.
    Web,
    /// A file saved inside one of the download folders, on this device or on
    /// a network share the person chose as one.
    Saved,
    /// Anything else: mpv's own protocols (`edl://`, `av://`, `memory://`
    /// and the like, which reach local files and devices), `file://` URLs,
    /// and files outside the download folders, shares included (opening one
    /// hands the Windows sign-in to its host).
    Refused,
};

/// Sorts `source`, which comes from an add-on or a pasted link and so is
/// never trusted. `resolvedRoots` are the download folders as
/// `downloads::resolveRoots` gives them.
[[nodiscard]] PlayableSource classifyPlayableSource(const QString& source,
                                                    const QStringList& resolvedRoots);

}  // namespace halo::core
