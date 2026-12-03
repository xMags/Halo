#pragma once

#include "error/Error.h"

#include <QJsonValue>
#include <QList>
#include <QString>

#include <optional>

namespace halo::core {

/// A pasted magnet's request as a server answers it (`POST /magnets`,
/// `GET /magnets/:id`). Everything is untrusted and checked strictly: a state
/// outside the fixed list, a size that is not a whole non-negative number, an
/// id of the wrong shape, or a play link whose path is not exactly
/// `/play/m1.<token>/<file name>` makes the whole answer an error. A play
/// link is kept only as that path, rebuilt on the signed-in server, because
/// the server writes its links on its public address, which may be another
/// host than the one this app talks to, and whatever host it names is never
/// opened. Names are display only, so they are cut rather than refused. The
/// same rules as `packages/core/src/magnets/readers.ts`, held to the same
/// vectors.

enum class MagnetState { Ready, NotCached, Downloading, NoVideo, TooLarge, Failed };

struct MagnetFile {
    QString id;
    QString name;
    qint64 sizeBytes = 0;
    std::optional<int> season;
    std::optional<int> episode;
    /// On the signed-in server, never the host the answer named.
    QString playUrl;
};

struct MagnetIdentity {
    /// `movie` or `series`.
    QString type;
    QString id;
    QString name;
    std::optional<QString> year;
    std::optional<QString> poster;
};

struct MagnetRequest {
    QString id;
    MagnetState state = MagnetState::Failed;
    std::optional<QString> reason;
    QString name;
    qint64 sizeBytes = 0;
    double progress = 0.0;
    /// Only a ready request has files, and it always has some.
    QList<MagnetFile> files;
    std::optional<MagnetIdentity> identified;
};

/// The state as the server spells it (`not_cached`).
[[nodiscard]] QString magnetStateName(MagnetState state);

/// `/play/<token>/<file name>` on `serverUrl`, or nothing when the link is
/// not exactly that shape. The link's own scheme, host and port are checked
/// but never used.
[[nodiscard]] std::optional<QString> magnetPlayLinkOn(const QString& url, const QString& serverUrl);

/// One magnet answer, its play links rebuilt on `serverUrl`. An
/// `InvalidResponse` error when anything is out of shape.
[[nodiscard]] Result<MagnetRequest> readMagnet(const QJsonValue& value, const QString& serverUrl);

/// A magnet request id as the server mints them, checked before it goes into a path.
[[nodiscard]] bool isMagnetId(const QString& id);

}  // namespace halo::core
