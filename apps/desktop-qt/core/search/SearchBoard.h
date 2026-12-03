#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

namespace halo::core {

/// How one query's answers become the results a search shows, and how they
/// change afterwards. The catalogs' answers are ranked once, when the results
/// are revealed; from then on a late answer only fills in the details of a
/// title already shown or appends titles after the last one, judged by the
/// thresholds the reveal was judged by. Nothing shown moves or goes until the
/// next query. The same rules as `packages/core/src/search/board.ts`, held to
/// the same vectors.

/// Short enough to feel live while typing, long enough not to ask every add-on per keystroke.
inline constexpr int kSearchDebounceMs = 250;
inline constexpr int kSearchMinimumQuery = 2;
/// No title is longer, and the server caps a catalog's search text well above it.
inline constexpr int kSearchMaximumQuery = 120;
/// At most this many recent searches, as many as fit on one line.
inline constexpr int kSearchRecentShown = 6;
inline constexpr int kSearchSuggestionLimit = 5;
/// No later than this after asking, once any catalog has answered with titles.
inline constexpr int kSearchRevealDeadlineMs = 1200;
/// A person's films are waited for this long after asking, so they rank among the results.
inline constexpr int kSearchCreditsDeadlineMs = 2000;
/// The first titles' poster links are checked before the reveal: this many, for no longer than the
/// deadline.
inline constexpr int kSearchPosterCheckLimit = 24;
inline constexpr int kSearchPosterCheckDeadlineMs = 2000;

/// One catalog entry as the search reads it: a title preview that may also
/// carry `imdb_id` (what the TMDB add-on sends beside its own id) and
/// `posterMissing` (the poster link was tried and its host has no such image).
using SearchTitle = QJsonObject;

/// One searchable catalog: an add-on's film or series catalog that takes a
/// `search` extra and needs nothing else.
struct BoardTarget {
    QString key;
    QString addonId;
    QString addonName;
    QString type;
    QString id;
    QString title;
};

/// One catalog's answer, with where its add-on stands in the effective order.
struct SearchAnswer {
    BoardTarget target;
    QList<SearchTitle> titles;
    int addonRank = 0;
};

/// What was typed, trimmed, with its name and year read apart: "dune 2021" is "dune" from 2021.
struct SearchQueryParts {
    QString full;
    QString name;
    std::optional<int> year;

    friend bool operator==(const SearchQueryParts&, const SearchQueryParts&) = default;
};

/// A trailing four-digit number from 1888 to `currentYear` + 2 is the year,
/// and the name is the query without it. It needs a word before it, so a
/// query that is only a year ("1917") keeps it as the name.
[[nodiscard]] SearchQueryParts parseSearchQuery(const QString& query, int currentYear);
[[nodiscard]] SearchQueryParts parseSearchQuery(const QString& query);

/// At most `kSearchMaximumQuery` UTF-16 units, never splitting a surrogate
/// pair. Not trimmed: callers trim.
[[nodiscard]] QString cappedQuery(const QString& text);
/// Whether a query, trimmed, is long enough to search.
[[nodiscard]] bool isSearchableQuery(const QString& query);
/// Whether a catalog of this kind is searched: films and series, never TV
/// channels or debrid file lists.
[[nodiscard]] bool isSearchedCatalogType(const QString& type);

/// The catalogs a search asks, in add-on order: films and series that take a
/// `search` extra. Only the query is sent, so a catalog that also insists on
/// another extra (a genre, say) cannot answer and is left out rather than
/// reported as an add-on that failed. `addons` are objects with `id` and a
/// `manifest` holding `name` and `catalogs`.
[[nodiscard]] QList<BoardTarget> searchTargets(const QJsonArray& addons);

/// One title of the merged answers and what it is ranked by.
struct RankedTitle {
    SearchTitle title;
    /// The better of its name's relevance to the full query and to the name
    /// alone; lower is better.
    int tier = 6;
    /// The query has a year and the title's release line has the same one.
    bool yearMatches = false;
    /// A release year and a poster that can be drawn.
    bool complete = false;
    /// How many catalogs listed it.
    int copies = 1;
    /// The best index it had in any catalog's own list.
    int bestPosition = 0;
    /// The best rank of any add-on that listed it.
    int addonRank = 0;
    /// Every identity any of its copies is known by.
    QStringList identities;
};

/// The thresholds the revealed list was judged by, kept so later answers are
/// judged by the same.
struct RevealCutoffs {
    /// Some title shares a word with the query, so those sharing none go.
    bool dropUnrelated = false;
    /// Enough titles hold every word, so those holding only some go.
    bool dropSomeWords = false;
    /// Enough complete titles, so those without a poster go.
    bool dropArtless = false;
    /// The query is a person's name: their complete titles stay although
    /// their names share no word with it.
    bool keepCredited = false;

    friend bool operator==(const RevealCutoffs&, const RevealCutoffs&) = default;
};

/// What the words typed stand for: a title's name (or nothing known), or
/// exactly some person's name.
enum class SearchQueryMeaning { Title, Person };

/// Whether a title has no poster worth drawing: none or a stand-in unless it
/// has an IMDb id (the poster service draws those), or a link known to lead
/// nowhere.
[[nodiscard]] bool isArtless(const SearchTitle& title);

/// A single title ranked against the query, as one copy at `position` of an
/// add-on at `addonRank`.
[[nodiscard]] RankedTitle rankOne(const SearchTitle& title, const SearchQueryParts& query,
                                  int position, int addonRank);
/// Whether the title's name is exactly the query.
[[nodiscard]] bool namesQueryExactly(const RankedTitle& title);

/// The thresholds for a reveal. A person's name counts as one only while no
/// title is named exactly that; then the person's work stays and titles
/// holding only some of the name's words go, however few hold all of them.
[[nodiscard]] RevealCutoffs computeCutoffs(const QList<RankedTitle>& ranked,
                                           SearchQueryMeaning meaning = SearchQueryMeaning::Title);
/// Whether a title is shown under these thresholds. One with neither a
/// poster nor a year never is.
[[nodiscard]] bool passesCutoffs(const RankedTitle& title, const RevealCutoffs& cutoffs);

/// Every answer as one list: product codes dropped, years read out of names,
/// copies of one title merged, then ordered by tier, a matching year (when
/// the query has one), completeness, more copies, a better position in a
/// catalog's own list, and a better add-on rank. Copies are merged in turns
/// by position and then add-on rank, so the result does not depend on the
/// order the answers are passed in.
[[nodiscard]] QList<RankedTitle> rankForReveal(const QList<SearchAnswer>& answers,
                                               const SearchQueryParts& query);

/// The index of the first title when it is named by the query (tier 0 or 1)
/// and, when the query has a year, from that year.
[[nodiscard]] std::optional<int> chooseRevealTopMatch(const QList<RankedTitle>& ranked,
                                                      const SearchQueryParts& query);

/// The poster links of the first `limit` titles a reveal of these answers
/// would show, in screen order: the ones worth knowing to be missing before
/// the results are laid out.
[[nodiscard]] QStringList revealPosterLinks(const QList<SearchAnswer>& answers,
                                            const SearchQueryParts& query,
                                            SearchQueryMeaning meaning, int limit);

enum class RevealDecision { Wait, Reveal };

/// Whether a query's results are shown yet. Every catalog settled (or none to
/// ask) reveals at once; otherwise the deadline reveals once some answer has
/// titles, and with none the page waits for the first one or for every
/// catalog to settle.
[[nodiscard]] RevealDecision decideReveal(int pending, int total, int answeredWithItems,
                                          qint64 sinceAskedMs);

/// What one query's results showed when they were revealed.
struct RevealedSet {
    /// In screen order, without the top match.
    QList<SearchTitle> titles;
    std::optional<SearchTitle> topMatch;
    RevealCutoffs cutoffs;
};

/// What a later answer changed: titles already shown that gained details, in
/// place, and new titles after the last.
struct BoardDiff {
    struct Update {
        int index = 0;
        SearchTitle title;
    };
    /// Board index and the title as it now reads (same id, kind and name).
    QList<Update> updates;
    /// In order; the first lands at the index after the board's last title
    /// before this answer.
    QList<SearchTitle> appends;
    /// The top match as it now reads, when a later copy filled it in.
    std::optional<SearchTitle> topMatchUpdate;

    [[nodiscard]] bool isEmpty() const {
        return updates.isEmpty() && appends.isEmpty() && !topMatchUpdate.has_value();
    }
};

/// One query's revealed results, which only ever grow at the end once shown.
/// A later answer fills in the details of a title already shown (never its
/// id, kind, name or place) and appends titles that pass the reveal's
/// thresholds. Only a new board (a new query) lays the list out again.
class SearchBoard {
public:
    /// Ranks every answer so far and keeps the result, replacing any earlier
    /// reveal on this board.
    RevealedSet reveal(const QList<SearchAnswer>& answers, const SearchQueryParts& query,
                       SearchQueryMeaning meaning = SearchQueryMeaning::Title);

    /// A catalog that answered after the reveal. Ignored before one.
    BoardDiff absorb(const SearchAnswer& late);

    /// The query turned out to be a person's name only after the reveal: from
    /// now on their complete titles pass although their names share no word
    /// with it. Only ever lets more in. False, changing nothing, before a
    /// reveal, when the rule is already on, or when a title shown is named
    /// exactly the query.
    bool admitPersonWork();

    [[nodiscard]] bool revealed() const noexcept { return revealed_; }
    [[nodiscard]] const QList<SearchTitle>& titles() const noexcept { return titles_; }
    [[nodiscard]] const std::optional<SearchTitle>& topMatch() const noexcept { return topMatch_; }
    [[nodiscard]] const RevealCutoffs& cutoffs() const noexcept { return cutoffs_; }

private:
    void claim(int slot, const QStringList& identities);
    [[nodiscard]] std::optional<int> find(const QStringList& identities) const;

    bool revealed_ = false;
    SearchQueryParts query_;
    RevealCutoffs cutoffs_;
    QList<SearchTitle> titles_;
    std::optional<SearchTitle> topMatch_;
    QHash<QString, int> slots_;
};

/// Past searches holding what is typed, most recent first, then the names
/// found for it (people and titles, best first), each once and never the
/// typed text itself. `history` is newest first.
[[nodiscard]] QStringList searchSuggestions(const QStringList& history, const QString& typed,
                                            const QStringList& found = {},
                                            int limit = kSearchSuggestionLimit);

/// The note over a search some catalogs did not answer: every one failed, or
/// the add-ons that did not, each named once.
[[nodiscard]] QString searchFailureNote(const QStringList& failedAddonNames, int total);
/// "Still asking N more catalog(s)...".
[[nodiscard]] QString searchStillAskingNote(int pending);

}  // namespace halo::core
