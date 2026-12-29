#include "browse/HomeRows.h"

#include "api/Json.h"
#include "rules/SearchResults.h"

#include <QHash>
#include <QRegularExpression>

#include <algorithm>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

/// Below this the viewer opened something and left; the row does not count.
constexpr double kMinimumStartedFraction = 0.02;
/// At or above this nothing is left worth returning to, flag or no flag.
constexpr double kFinishedFraction = 0.95;

QHash<QString, LibraryItem> activeLibraryById(const QList<LibraryItem>& library) {
    QHash<QString, LibraryItem> byId;
    for (const LibraryItem& item : library) {
        if (!item.removedAt.has_value() || *item.removedAt == 0) {
            byId.insert(item.id, item);
        }
    }
    return byId;
}

QList<WatchState> newestFirst(QList<WatchState> states) {
    std::ranges::stable_sort(
        states, [](const WatchState& a, const WatchState& b) { return a.updatedAt > b.updatedAt; });
    return states;
}

struct Kind {
    QString plural;
    QString singular;
};

/// The kind as a shelf title spells it, plural ("Popular Movies") and
/// singular ("Latest Movie Releases").
Kind kindLabels(const QString& type) {
    if (type == u"movie"_s) {
        return {u"Movies"_s, u"Movie"_s};
    }
    if (type == u"series"_s) {
        return {u"Series"_s, u"Series"_s};
    }
    const QString word = type.isEmpty() ? type : type.at(0).toUpper() + type.mid(1);
    return {word, word};
}

/// Words that already say what kind a catalog holds, so the kind is not added twice. A server
/// lists home videos as movies; "video" alone is left out: it is often part of a service's name.
bool saysKind(const QString& name, const QString& type) {
    static const QRegularExpression movie(u"\\b(movies?|films?|cinema|videos)\\b"_s,
                                          QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression series(u"\\b(series|shows?|tv)\\b"_s,
                                           QRegularExpression::CaseInsensitiveOption);
    if (type == u"movie"_s) {
        return movie.match(name).hasMatch();
    }
    if (type == u"series"_s) {
        return series.match(name).hasMatch();
    }
    return name.contains(type, Qt::CaseInsensitive);
}

/// Plural nouns a catalog name can end on, where the kind reads as a modifier
/// in front ("Latest Movie Releases") rather than tacked on behind ("Latest
/// Releases Movies").
bool isTrailingNoun(const QString& word) {
    static const QSet<QString> nouns{u"additions"_s, u"arrivals"_s, u"favorites"_s, u"favourites"_s,
                                     u"gems"_s,      u"hits"_s,     u"picks"_s,     u"premieres"_s,
                                     u"releases"_s,  u"titles"_s};
    return nouns.contains(word.toLower());
}

const QRegularExpression& addonSuffix() {
    static const QRegularExpression pattern(u"\\s*\\badd-?on\\z"_s,
                                            QRegularExpression::CaseInsensitiveOption);
    return pattern;
}

struct Prefix {
    QString rest;
    std::optional<QString> acronym;
};

/// Add-ons often prefix their catalogs with their own name ("TMDB - Latest
/// Releases"), which the source line beside the title already gives. The
/// prefix goes when it is an acronym or the add-on's own name or first word;
/// anything else could be part of the title and stays.
Prefix splitAddonPrefix(const QString& name, const QString& addonName) {
    // "TMDB - Latest", "TMDB: Latest", "TMDB | Latest": a prefix and the rest.
    static const QRegularExpression separated(u"^(.+?)(?:\\s+[-–—|]\\s+|:\\s+)(.+)\\z"_s);
    static const QRegularExpression acronymPattern(u"^[A-Z0-9]{2,6}\\z"_s);
    const QRegularExpressionMatch match = separated.match(name);
    if (!match.hasMatch()) {
        return {name, std::nullopt};
    }
    const QString prefix = match.captured(1).trimmed();
    const QString rest = match.captured(2).trimmed();
    if (acronymPattern.match(prefix).hasMatch()) {
        return {rest, prefix};
    }
    QString addon = addonName;
    addon.remove(addonSuffix());
    addon = addon.trimmed().toLower();
    const QString lower = prefix.toLower();
    if (lower == addon || lower == addon.section(QRegularExpression(u"\\s+"_s), 0, 0)) {
        return {rest, std::nullopt};
    }
    return {name, std::nullopt};
}

}  // namespace

QString itemType(const QString& itemId) {
    const qsizetype separator = itemId.indexOf(u':');
    return separator < 0 ? u"movie"_s : itemId.left(separator);
}

QString itemMetaId(const QString& itemId) {
    const qsizetype separator = itemId.indexOf(u':');
    return separator < 0 ? itemId : itemId.mid(separator + 1);
}

bool isFinishedWatchState(const WatchState& state) {
    if (state.watched) {
        return true;
    }
    return state.durationSec > 0 && state.positionSec / state.durationSec >= kFinishedFraction;
}

ContinueShelf buildContinueShelf(const QList<WatchState>& watchStates,
                                 const QList<LibraryItem>& library,
                                 const NextEpisodeLookupFunction& lookup, int maximumCards,
                                 int maximumRequests) {
    const QHash<QString, LibraryItem> libById = activeLibraryById(library);
    ContinueShelf shelf;
    QSet<QString> claimed;
    for (const WatchState& row : newestFirst(watchStates)) {
        // Newest first, so nothing further could outrank what is already here.
        if (shelf.cards.size() >= maximumCards) {
            break;
        }
        // The library fills in a name and poster the row itself did not carry;
        // a row with no name at all cannot be drawn and does not speak for
        // its show.
        const auto entry = libById.constFind(row.itemId);
        const std::optional<QString> name =
            row.name.has_value()
                ? row.name
                : (entry != libById.constEnd() ? std::optional(entry->name) : std::nullopt);
        if (row.durationSec <= 0 || !name.has_value() || name->isEmpty() ||
            claimed.contains(row.itemId)) {
            continue;
        }
        const bool finished = isFinishedWatchState(row);
        if (!finished && row.positionSec / row.durationSec <= kMinimumStartedFraction) {
            continue;
        }
        // From here the row answers for its show, whether or not it draws a card.
        claimed.insert(row.itemId);
        ContinueCard card;
        card.itemId = row.itemId;
        card.type = itemType(row.itemId);
        card.metaId = itemMetaId(row.itemId);
        card.name = *name;
        card.poster = row.poster.has_value()
                          ? row.poster
                          : (entry != libById.constEnd() ? entry->poster : std::nullopt);
        if (!finished) {
            card.kind = ContinueCard::Kind::Resume;
            card.videoId = row.videoId;
            card.positionSec = row.positionSec;
            card.durationSec = row.durationSec;
            shelf.cards.append(card);
            continue;
        }
        if (card.type != u"series"_s) {
            continue;
        }
        const ContinueNextRequest request{row.itemId, card.type, card.metaId, row.videoId};
        const NextEpisodeLookup next = lookup(request);
        if (next.state == NextEpisodeLookup::State::Unknown) {
            if (shelf.requests.size() < maximumRequests) {
                shelf.requests.append(request);
            }
            continue;
        }
        if (next.state == NextEpisodeLookup::State::None || next.videoId.isEmpty()) {
            continue;
        }
        card.kind = ContinueCard::Kind::Next;
        card.videoId = next.videoId;
        shelf.cards.append(card);
    }
    return shelf;
}

QJsonArray buildLibraryRow(const QList<LibraryItem>& library, const QString& typeFilter) {
    QList<LibraryItem> kept;
    for (const LibraryItem& item : library) {
        if ((item.removedAt.has_value() && *item.removedAt != 0) ||
            (!typeFilter.isEmpty() && item.type != typeFilter)) {
            continue;
        }
        kept.append(item);
    }
    std::ranges::stable_sort(
        kept, [](const LibraryItem& a, const LibraryItem& b) { return a.addedAt > b.addedAt; });
    QJsonArray row;
    for (const LibraryItem& item : kept) {
        QJsonObject meta{{u"id"_s, item.id.mid(item.type.size() + 1)},
                         {u"type"_s, item.type},
                         {u"name"_s, item.name}};
        if (item.poster.has_value()) {
            meta.insert(u"poster"_s, *item.poster);
        }
        row.append(meta);
    }
    return row;
}

bool matchesHomeFilter(HomeFilter filter, const QString& type) {
    if (filter == HomeFilter::All) {
        return true;
    }
    return (filter == HomeFilter::Series) == (type == u"series"_s);
}

QJsonArray buildRecentlyWatchedRow(const QList<WatchState>& watchStates,
                                   const QList<LibraryItem>& library, const QSet<QString>& exclude,
                                   HomeFilter filter, int limit) {
    const QHash<QString, LibraryItem> libById = activeLibraryById(library);
    QSet<QString> seen;
    QJsonArray shelf;
    for (const WatchState& row : newestFirst(watchStates)) {
        if (shelf.size() >= limit) {
            break;
        }
        if (exclude.contains(row.itemId) || seen.contains(row.itemId)) {
            continue;
        }
        seen.insert(row.itemId);
        const auto entry = libById.constFind(row.itemId);
        const std::optional<QString> name =
            row.name.has_value()
                ? row.name
                : (entry != libById.constEnd() ? std::optional(entry->name) : std::nullopt);
        if (!name.has_value() || name->isEmpty()) {
            continue;
        }
        const QString type = itemType(row.itemId);
        if (!matchesHomeFilter(filter, type)) {
            continue;
        }
        QJsonObject meta{{u"id"_s, itemMetaId(row.itemId)}, {u"type"_s, type}, {u"name"_s, *name}};
        const std::optional<QString> poster =
            row.poster.has_value() ? row.poster
                                   : (entry != libById.constEnd() ? entry->poster : std::nullopt);
        if (poster.has_value()) {
            meta.insert(u"poster"_s, *poster);
        }
        shelf.append(meta);
    }
    return shelf;
}

bool isHomeCatalogType(const QString& type) {
    return type == u"movie"_s || type == u"series"_s;
}

ShelfLabels catalogShelfLabels(const std::optional<QString>& catalogName, const QString& type,
                               const QString& addonName) {
    const Kind kind = kindLabels(type);
    const Prefix split = splitAddonPrefix(catalogName.value_or(QString()).trimmed(), addonName);
    QString addon = addonName;
    addon.remove(addonSuffix());
    const QString source = (split.acronym.has_value() ? *split.acronym : addon.trimmed()).toUpper();
    const QString& name = split.rest;
    if (name.isEmpty()) {
        return {kind.plural, source};
    }
    if (saysKind(name, type)) {
        return {name, source};
    }
    QStringList words = name.split(QRegularExpression(u"\\s+"_s));
    if (words.size() > 1 && isTrailingNoun(words.last())) {
        const QString last = words.takeLast();
        words.append(kind.singular);
        words.append(last);
        return {words.join(u' '), source};
    }
    return {u"%1 %2"_s.arg(name, kind.plural), source};
}

std::vector<int> selectFeatured(HomeFilter filter, const QJsonArray& candidates, int count) {
    std::vector<int> selected;
    if (count <= 0) {
        return selected;
    }
    QSet<QString> seen;
    for (const bool wantBackdrop : {true, false}) {
        for (int index = 0; index < candidates.size(); ++index) {
            if (static_cast<int>(selected.size()) == count) {
                return selected;
            }
            const QJsonObject candidate = candidates.at(index).toObject();
            const QString id = json::optionalString(candidate, u"id"_s).value_or(QString());
            const QString type = json::optionalString(candidate, u"type"_s).value_or(QString());
            const QString key = id.isEmpty() ? QString() : type + u':' + id;
            const bool hasBackdrop =
                !json::optionalString(candidate, u"background"_s).value_or(QString()).isEmpty();
            if (hasBackdrop != wantBackdrop) {
                continue;
            }
            if (key.isEmpty() || !matchesHomeFilter(filter, type) || seen.contains(key)) {
                continue;
            }
            seen.insert(key);
            selected.push_back(index);
        }
    }
    return selected;
}

}  // namespace halo::core
