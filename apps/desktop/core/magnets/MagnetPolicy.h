#pragma once

#include "magnets/MagnetReaders.h"

#include <QString>

#include <functional>
#include <optional>

namespace halo::core {

/// What Search's action card says about a pasted magnet, and which file of a
/// resolved magnet stands for a video of a title page. A magnet's files are
/// never listed. A ready, identified magnet only opens its title page, and is
/// offered on that page as one source: a film (video id equal to the matched
/// `tt` id) by its largest file, an episode (`tt...:season:episode` of the
/// matched id) by the largest file the server read that same season and
/// episode from. The same rules as `packages/core/src/magnets/policy.ts`,
/// held to the same vectors.

/// Where the app stands with the pasted magnet.
enum class MagnetPhase {
    /// The server has no magnets for this account.
    Unavailable,
    /// Asked, or waiting to learn whether the server has magnets.
    Checking,
    /// The server answered; the card follows its request.
    Answered,
    /// The server could not be reached or answered badly.
    Failed,
    /// The viewer cancelled a download from the card.
    Stopped,
};

enum class MagnetCardTone { Accent, Warn, Bad, Mute };

/// The card's one action. Open title is the accent button with the Enter hint.
enum class MagnetCardAction { None, OpenTitle, Cancel, PlayUnidentified, Retry };

struct MagnetCardInput {
    MagnetPhase phase = MagnetPhase::Unavailable;
    /// The magnet's own `dn`, display only; may be empty.
    QString linkName;
    std::optional<MagnetRequest> request;
    /// The server fetches only torrents its debrid account already holds.
    bool cachedOnly = true;
    /// How a size reads ("8.42 GB"); the input is empty for unknown.
    std::function<QString(std::optional<qint64>)> formatSize;
};

struct MagnetCard {
    MagnetCardTone tone = MagnetCardTone::Mute;
    /// The matched title's poster leads instead of the magnet glyph.
    bool showsPoster = false;
    QString title;
    /// The meta row: a value in mono, a plain value, a second value in mono.
    QString mono;
    QString plain;
    QString tail;
    QString secondary;
    /// 0 to 1 while a download is under way.
    std::optional<double> progress;
    MagnetCardAction action = MagnetCardAction::None;
    QString actionLabel;
    /// The matched title, for the poster and Open title.
    std::optional<MagnetIdentity> identity;
    /// The file Play as unidentified video plays.
    std::optional<MagnetFile> unidentifiedFile;
};

[[nodiscard]] QString magnetToneName(MagnetCardTone tone);
[[nodiscard]] QString magnetActionName(MagnetCardAction action);

/// The biggest file, the first of equals; nothing for an empty list.
[[nodiscard]] std::optional<MagnetFile> largestMagnetFile(const QList<MagnetFile>& files);

[[nodiscard]] MagnetCard buildMagnetCard(const MagnetCardInput& input);

/// The file of a ready, identified magnet that stands for this title page's
/// video, or nothing.
[[nodiscard]] std::optional<MagnetFile> magnetFileFor(const MagnetRequest& magnet,
                                                      const QString& type, const QString& videoId);

}  // namespace halo::core
