#pragma once

#include "api/Types.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QSet>
#include <QString>

#include <functional>
#include <optional>
#include <vector>

namespace halo::core {

/// Pure builders for Home's rows and the navigation pane's shortcuts, ported
/// from the native WinUI Halo Desktop (`ContinueShelfPolicy` and
/// `HomeStatePolicy`) so both desktop clients pick the same titles from the
/// same data. The same rules as the retired Tauri client's `src/home/homeRows.ts`.

/// The most cards the continue shelf shows, and the most lookups one pass asks for.
inline constexpr int kContinueCardLimit = 8;
/// The most titles the recently watched shelf shows, as on the phone.
inline constexpr int kRecentlyWatchedLimit = 15;

/// Watch rows key their title as `type:metaId`. A bare id with no prefix is a
/// film, which is how the oldest rows are shaped. The type never contains a
/// colon; the meta id may (kitsu ids), so only the first colon splits.
[[nodiscard]] QString itemType(const QString& itemId);
[[nodiscard]] QString itemMetaId(const QString& itemId);

/// Whether nothing is left of this row worth returning to: the watched flag,
/// or 95 % of it played.
[[nodiscard]] bool isFinishedWatchState(const WatchState& state);

/// What a finished episode's successor is known to be.
struct NextEpisodeLookup {
    enum class State { Unknown, None, Resolved };
    State state = State::Unknown;
    /// The successor's video id, when resolved.
    QString videoId;
};

/// A series whose newest row is finished and whose successor is not known yet.
struct ContinueNextRequest {
    QString itemId;
    QString type;
    QString metaId;
    /// The finished episode to step past; also the lookup's key.
    QString videoId;

    friend bool operator==(const ContinueNextRequest&, const ContinueNextRequest&) = default;
};

struct ContinueCard {
    /// `Resume` carries the stored position; `Next` was never started.
    enum class Kind { Resume, Next };
    Kind kind = Kind::Resume;
    QString itemId;
    QString type;
    QString metaId;
    QString videoId;
    QString name;
    std::optional<QString> poster;
    double positionSec = 0.0;
    double durationSec = 0.0;
};

struct ContinueShelf {
    QList<ContinueCard> cards;
    QList<ContinueNextRequest> requests;
};

using NextEpisodeLookupFunction = std::function<NextEpisodeLookup(const ContinueNextRequest&)>;

/// The continue shelf, newest activity first. A show is represented by
/// whatever it did most recently, and only once: left partway through, it
/// resumes; finished, a series advances to its next episode (a film simply
/// leaves). A finished episode whose successor has not been looked up
/// contributes a request instead of a card, so the shelf paints from what is
/// already known and gains the promoted card once the lookup answers.
[[nodiscard]] ContinueShelf buildContinueShelf(const QList<WatchState>& watchStates,
                                               const QList<LibraryItem>& library,
                                               const NextEpisodeLookupFunction& lookup,
                                               int maximumCards = kContinueCardLimit,
                                               int maximumRequests = kContinueCardLimit);

/// Active library entries as title previews, newest addition first.
/// `typeFilter` empty keeps every kind.
[[nodiscard]] QJsonArray buildLibraryRow(const QList<LibraryItem>& library,
                                         const QString& typeFilter);

/// Home's kind filter. Anything that is not a series counts as a movie, as natively.
enum class HomeFilter { All, Movie, Series };
[[nodiscard]] bool matchesHomeFilter(HomeFilter filter, const QString& type);

/// Playback history: the last distinct titles played, newest first, at any
/// progress, so a finished series is still one click from a rewatch. Titles
/// already on the continue shelf (`exclude`, by item id) are left out. The
/// row's own name and poster come first, the library entry's only fill in; a
/// row nothing names is dropped.
[[nodiscard]] QJsonArray buildRecentlyWatchedRow(const QList<WatchState>& watchStates,
                                                 const QList<LibraryItem>& library,
                                                 const QSet<QString>& exclude, HomeFilter filter,
                                                 int limit = kRecentlyWatchedLimit);

/// Whether a catalog of this type belongs on Home. Only films and series do:
/// add-ons also publish account listings under other types (a debrid
/// service's file list is `other`), whose entries are raw release names and hashes with no
/// artwork, not titles to browse.
[[nodiscard]] bool isHomeCatalogType(const QString& type);

struct ShelfLabels {
    QString title;
    /// The add-on the shelf comes from, as the mono line beside the title.
    QString source;

    friend bool operator==(const ShelfLabels&, const ShelfLabels&) = default;
};

/// How a catalog shelf is labelled: the catalog's name with its kind
/// ("Popular Movies"), and the add-on it comes from ("CINEMETA"). A name that
/// already says its kind ("Trending Movies", "Top TV") is kept as it is, one
/// ending on a plural noun takes the kind in front ("Latest Movie Releases"),
/// and a catalog with no name is titled by its kind. The add-on's own prefix
/// leaves the title for the source line, as its short form when it has one
/// ("TMDB" over "The Movie Database Addon").
[[nodiscard]] ShelfLabels catalogShelfLabels(const std::optional<QString>& catalogName,
                                             const QString& type, const QString& addonName);

/// Picks up to `count` titles for the featured carousel, in catalog order,
/// never repeating a title two catalogs both list. Titles with a backdrop go
/// first, because the carousel draws them full width and a stretched poster
/// looks wrong; the rest only top the strip up when backdrops run short. Two
/// ordered passes rather than a sort keep each add-on's own ranking.
/// Returns indices into `candidates`.
[[nodiscard]] std::vector<int> selectFeatured(HomeFilter filter, const QJsonArray& candidates,
                                              int count);

}  // namespace halo::core
