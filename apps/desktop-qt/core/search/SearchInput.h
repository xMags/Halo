#pragma once

#include <QString>

namespace halo::core {

/// What the search box holds: words to search the catalogs for, or a link (or
/// bare id) that names one thing directly. Hand-written on purpose: what
/// counts as a web link here is what playback may open, so the rules are
/// spelled out rather than left to a general URL parser, which would accept
/// (and normalise) more than the player should be handed. The same rules as
/// `packages/core/src/search/input.ts`, held to the same vectors.
struct SearchInput {
    enum class Kind {
        Text,
        /// `tt` and 7 to 10 digits, lower case.
        ImdbTitle,
        /// `nm` and 7 to 10 digits, lower case.
        ImdbPerson,
        TvdbNumeric,
        /// `displayName` is the decoded slug, for showing only.
        TvdbSlug,
        /// 40 lower-case hex characters; `displayName` is the decoded `dn`,
        /// for showing only. Trackers are never kept.
        Magnet,
        /// The link as given (checked), its host in lower case, and what the
        /// player calls it.
        WebLink,
        /// A sentence for the viewer.
        Unsupported,
    };

    Kind kind = Kind::Text;
    QString imdbId;
    QString personId;
    QString tvdbId;
    /// `series` or `movie`, for the two TVDB kinds.
    QString tvdbKind;
    QString infoHash;
    QString url;
    QString host;
    QString displayName;
    QString reason;

    friend bool operator==(const SearchInput&, const SearchInput&) = default;
};

/// The kind's name as the vectors spell it ("imdbTitle", "webLink", ...).
[[nodiscard]] QString searchInputKindName(SearchInput::Kind kind);

/// The longest link that counts as a web link.
inline constexpr int kSearchWebLinkMaxLength = 2048;
/// The most of a magnet's `dn` (or a TVDB slug) kept for showing.
inline constexpr int kSearchMagnetNameMaxLength = 200;
/// The most of a link's file name the player shows as its title.
inline constexpr int kSearchWebLinkTitleMaxLength = 120;

/// Reads the box's text, trimmed of surrounding white space.
[[nodiscard]] SearchInput classifySearchInput(const QString& trimmed);

}  // namespace halo::core
