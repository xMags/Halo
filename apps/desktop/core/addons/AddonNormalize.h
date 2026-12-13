#pragma once

#include "error/Error.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>

#include <optional>

namespace halo::core::addons {

/// Add-on answers are untrusted third-party JSON. Everything a resolver
/// hands back passes through here first: only the fields Halo uses survive,
/// each bounded in length, and only http(s) links.
///
/// The same rules as `packages/core/src/addon/normalize.ts` and the cast
/// half of `resolve.ts`.

/// An add-on's name as it may be shown: control characters and runs of
/// space folded, and `Addon` for anything that looks like a link, a path or
/// a key (a name can be made to carry one).
[[nodiscard]] QString safeAddonName(const QJsonValue& name);

/// The playable streams of a `{streams: [...]}` answer (direct http(s)
/// links, never torrents, never actions), or nothing when the answer is not
/// that shape.
[[nodiscard]] std::optional<QJsonArray> normalizeStreams(const QJsonValue& answer);

/// The subtitles of a `{subtitles: [...]}` answer, each with an id, an
/// http(s) link and a language, or nothing when the answer is not that shape.
[[nodiscard]] std::optional<QJsonArray> normalizeSubtitles(const QJsonValue& answer);

/// A cast with pictures from an add-on (`app_extras.cast`): names and parts
/// as bounded text, photos only as https links, at most 40 people. Nothing
/// unless at least one person has a photo.
[[nodiscard]] std::optional<QJsonArray> sanitizeCast(const QJsonValue& cast);

/// Why an add-on request failed, in the words the server's `errors` use.
enum class AddonFailure {
    /// No answer in time.
    Timeout,
    /// The add-on answered with an error status.
    UpstreamHttp,
    /// The answer was not the JSON the protocol promises.
    InvalidResponse,
    /// Anything else: no connection, DNS, TLS.
    Unavailable,
};

/// One failed add-on, as the server reports it in a streams or subtitles
/// answer: `{id, name, code, status?, message}`.
[[nodiscard]] QJsonObject addonError(const QString& addonId, const QJsonValue& addonName,
                                     AddonFailure failure, int httpStatus = 0);

}  // namespace halo::core::addons
