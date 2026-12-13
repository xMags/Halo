#pragma once

#include "addons/AddonNormalize.h"
#include "api/Backend.h"
#include "async/Reply.h"
#include "net/HttpTransport.h"

#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

#include <functional>
#include <memory>
#include <optional>

namespace halo::core::addons {

namespace detail {
struct ResolverShared;
}

/// An installed add-on as resolution needs it.
struct ResolvableAddon {
    QString id;
    QString transportUrl;
    QJsonObject manifest;
};

/// Why one add-on request gave no answer.
struct AddonFetchError {
    AddonFailure failure = AddonFailure::Unavailable;
    /// The add-on's HTTP status, for `UpstreamHttp`.
    int status = 0;
};

/// A manifest fetched and checked, for the URL it came from.
struct ResolvedManifest {
    QString transportUrl;
    QJsonObject manifest;
};

/// Add-on resolution on the device: which installed add-ons to ask, in
/// what order, and how their answers combine. The API server runs the same
/// rules for an account (`packages/core/src/addon/resolve.ts`); the device
/// backend runs these for someone using Halo without an account.
///
/// Every request has its own time budget. Answers arrive once, from the
/// event loop; a cancelled operation answers `ErrorKind::Cancelled`. A
/// resolver dropped mid-operation leaves its operations running to their
/// end (they hold what they need). GUI thread only.
class AddonResolver {
public:
    /// The budget for each add-on request, as the server's.
    static constexpr int kDefaultTimeoutMilliseconds = 10'000;
    static constexpr int kMaxBingeGroupLength = 512;

    struct Options {
        std::shared_ptr<HttpTransport> transport;
        int timeoutMilliseconds = kDefaultTimeoutMilliseconds;
        /// Unix milliseconds, for the next episode's release date.
        std::function<qint64()> now;
    };

    explicit AddonResolver(Options options);

    /// One catalog from one add-on, without the entries that are actions.
    /// A failed add-on is a `ServerStatus` error carrying its status (an
    /// add-on's 429 is kept apart, so a caller can wait before asking again),
    /// `InvalidResponse`, or `Network` (a timeout too).
    Call fetchCatalog(const ResolvableAddon& addon, const QString& type, const QString& id,
                      const QMap<QString, QString>& extra, Reply<QJsonObject> reply) const;

    /// The first add-on that can describe this title, with the pictured cast
    /// of an installed TMDB add-on when that add-on sent none. Nothing when
    /// no add-on knows the title.
    Call resolveMetaWithCast(const QList<ResolvableAddon>& addons, const QString& type,
                             const QString& id, Reply<std::optional<QJsonObject>> reply) const;

    /// Asks every stream add-on at once: `{results: [{addon: {id, name},
    /// streams}], errors}`, add-ons with no playable stream left out.
    Call resolveStreams(const QList<ResolvableAddon>& addons, const QString& type,
                        const QString& videoId, Reply<QJsonObject> reply) const;

    /// Asks every subtitle add-on at once: `{results: [{addon, subtitles}],
    /// errors, hashMatched}`; `hashMatched` says a video hash was sent.
    Call resolveSubtitles(const QList<ResolvableAddon>& addons, const QString& type,
                          const QString& videoId, const SubtitleQuery& query,
                          Reply<QJsonObject> reply) const;

    /// The episode after `videoId`, and the same add-on's stream for it in
    /// the same binge group when that add-on is still installed:
    /// `{video, stream}`, either null. Nothing when no add-on can describe
    /// the title at all.
    Call resolveNextEpisode(const QList<ResolvableAddon>& addons, const NextEpisodeQuery& query,
                            Reply<std::optional<QJsonObject>> reply) const;

    /// Every URL's manifest, fetched at once and checked, all or nothing: the
    /// manifests in the URLs' order, or an `InvalidResponse` whose message is
    /// the sentence naming the first URL whose manifest could not be fetched
    /// or is not valid.
    Call fetchManifests(const QStringList& transportUrls,
                        Reply<QList<ResolvedManifest>> reply) const;

    /// Why a catalog request's extras are refused, or empty.
    [[nodiscard]] static QString catalogExtraProblem(const QMap<QString, QString>& extra);
    /// Why a subtitle query is refused, or empty.
    [[nodiscard]] static QString subtitleQueryProblem(const SubtitleQuery& query);

private:
    std::shared_ptr<const detail::ResolverShared> shared_;
};

}  // namespace halo::core::addons
