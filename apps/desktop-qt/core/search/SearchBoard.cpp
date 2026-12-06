#include "search/SearchBoard.h"

#include "api/Json.h"
#include "rules/SearchResults.h"

#include <QDate>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <numeric>
#include <utility>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

/// The first film was shot in 1888; a year beyond the next two is part of a name.
constexpr int kEarliestYear = 1888;
constexpr int kYearsAhead = 2;

constexpr int kExactNameTier = 0;
constexpr int kSomeWordsTier = 5;
constexpr int kUnrelatedTier = 6;
/// Titles holding every word that make the ones holding only some not worth showing.
constexpr int kEnoughNamed = 8;
/// Titles with a year and artwork that make the ones without artwork not worth showing.
constexpr int kEnoughComplete = 8;
/// Where an identity's title sits when it is the top match rather than a board index.
constexpr int kTopMatchSlot = -1;

QString textOf(const QJsonObject& meta, const QString& key) {
    return json::optionalString(meta, key).value_or(QString());
}

/// What JavaScript's `trim` and `\s` treat as white space: Unicode spaces
/// and the byte-order mark.
bool isJsSpace(QChar character) {
    return character.isSpace() || character == QChar(0xFEFF);
}

QString jsTrimmed(const QString& text) {
    qsizetype begin = 0;
    qsizetype end = text.size();
    while (begin < end && isJsSpace(text.at(begin))) {
        ++begin;
    }
    while (end > begin && isJsSpace(text.at(end - 1))) {
        --end;
    }
    return text.mid(begin, end - begin);
}

QStringList jsWords(const QString& text) {
    QStringList words;
    QString current;
    for (const QChar character : text) {
        if (isJsSpace(character)) {
            if (!current.isEmpty()) {
                words.append(std::exchange(current, QString()));
            }
        } else {
            current.append(character);
        }
    }
    if (!current.isEmpty()) {
        words.append(current);
    }
    return words;
}

std::optional<int> yearOf(const SearchTitle& title) {
    const std::optional<QString> year = releaseYear(json::optionalString(title, u"releaseInfo"_s));
    if (!year.has_value()) {
        return std::nullopt;
    }
    return year->toInt();
}

void score(RankedTitle& ranked, const SearchQueryParts& query) {
    const QString name = textOf(ranked.title, u"name"_s);
    int tier = nameRelevance(name, query.full);
    if (query.name != query.full) {
        tier = std::min(tier, nameRelevance(name, query.name));
    }
    ranked.tier = tier;
    ranked.yearMatches = query.year.has_value() && yearOf(ranked.title) == query.year;
    ranked.complete = yearOf(ranked.title).has_value() && !isArtless(ranked.title);
}

/// The fields `fillMissingDetails` can change, so an answer that changes none
/// of them is no update.
bool sameDetails(const SearchTitle& a, const SearchTitle& b) {
    const auto same = [&a, &b](const QString& key) {
        return a.value(key) == b.value(key);
    };
    return same(u"poster"_s) &&
           (a.value(u"posterMissing"_s).toBool() == b.value(u"posterMissing"_s).toBool()) &&
           same(u"imdbRating"_s) && same(u"releaseInfo"_s) && same(u"description"_s);
}

}  // namespace

SearchQueryParts parseSearchQuery(const QString& query, int currentYear) {
    SearchQueryParts parts;
    parts.full = jsTrimmed(query);
    parts.name = parts.full;
    const QStringList words = jsWords(parts.full);
    if (words.size() < 2) {
        return parts;
    }
    const QString& last = words.last();
    static const QRegularExpression fourDigits(u"^[0-9]{4}\\z"_s);
    if (!fourDigits.match(last).hasMatch()) {
        return parts;
    }
    const int year = last.toInt();
    if (year < kEarliestYear || year > currentYear + kYearsAhead) {
        return parts;
    }
    const QString name = jsTrimmed(parts.full.left(parts.full.size() - last.size()));
    if (name.isEmpty()) {
        return parts;
    }
    parts.name = name;
    parts.year = year;
    return parts;
}

SearchQueryParts parseSearchQuery(const QString& query) {
    return parseSearchQuery(query, QDate::currentDate().year());
}

QString cappedQuery(const QString& text) {
    if (text.size() <= kSearchMaximumQuery) {
        return text;
    }
    qsizetype length = kSearchMaximumQuery;
    if (text.at(length - 1).isHighSurrogate()) {
        length -= 1;
    }
    return text.left(length);
}

bool isSearchableQuery(const QString& query) {
    return jsTrimmed(query).size() >= kSearchMinimumQuery;
}

bool isSearchedCatalogType(const QString& type) {
    return type == u"movie"_s || type == u"series"_s;
}

QList<BoardTarget> searchTargets(const QJsonArray& addons) {
    QList<BoardTarget> targets;
    for (const QJsonValue& addonValue : addons) {
        const QJsonObject addon = addonValue.toObject();
        const QString addonId = addon.value(u"id"_s).toString();
        const QJsonObject manifest = addon.value(u"manifest"_s).toObject();
        const QString addonName = manifest.value(u"name"_s).toString();
        for (const QJsonValue& catalogValue : manifest.value(u"catalogs"_s).toArray()) {
            const QJsonObject catalog = catalogValue.toObject();
            const QString type = catalog.value(u"type"_s).toString();
            if (!isSearchedCatalogType(type)) {
                continue;
            }
            const QJsonArray extra = catalog.value(u"extra"_s).toArray();
            bool searchable = false;
            bool needsMore = false;
            for (const QJsonValue& entry : extra) {
                const QJsonObject extraEntry = entry.toObject();
                const bool isSearch = extraEntry.value(u"name"_s).toString() == u"search"_s;
                searchable = searchable || isSearch;
                needsMore = needsMore || (extraEntry.value(u"isRequired"_s).toBool() && !isSearch);
            }
            for (const QJsonValue& name : catalog.value(u"extraSupported"_s).toArray()) {
                searchable = searchable || name.toString() == u"search"_s;
            }
            for (const QJsonValue& name : catalog.value(u"extraRequired"_s).toArray()) {
                needsMore = needsMore || name.toString() != u"search"_s;
            }
            if (!searchable || needsMore) {
                continue;
            }
            const QString catalogId = catalog.value(u"id"_s).toString();
            const QString catalogName = catalog.value(u"name"_s).toString();
            targets.append(BoardTarget{.key = addonId + u'/' + type + u'/' + catalogId,
                                       .addonId = addonId,
                                       .addonName = addonName,
                                       .type = type,
                                       .id = catalogId,
                                       .title = catalogName.isEmpty() ? addonName : catalogName});
        }
    }
    return targets;
}

bool isArtless(const SearchTitle& title) {
    return title.value(u"posterMissing"_s).toBool() ||
           (hasNoPoster(title) && !isImdbId(textOf(title, u"id"_s)));
}

RankedTitle rankOne(const SearchTitle& title, const SearchQueryParts& query, int position,
                    int addonRank) {
    RankedTitle ranked;
    ranked.title = title;
    ranked.tier = kUnrelatedTier;
    ranked.bestPosition = position;
    ranked.addonRank = addonRank;
    ranked.identities = titleIdentities(title);
    score(ranked, query);
    return ranked;
}

bool namesQueryExactly(const RankedTitle& title) {
    return title.tier == kExactNameTier;
}

bool passesCutoffs(const RankedTitle& title, const RevealCutoffs& cutoffs) {
    if (cutoffs.dropUnrelated && title.tier >= kUnrelatedTier &&
        !(cutoffs.keepCredited && title.complete)) {
        return false;
    }
    if (cutoffs.dropSomeWords && title.tier == kSomeWordsTier) {
        return false;
    }
    if (!isArtless(title.title)) {
        return true;
    }
    return yearOf(title.title).has_value() && !cutoffs.dropArtless;
}

RevealCutoffs computeCutoffs(const QList<RankedTitle>& ranked, SearchQueryMeaning meaning) {
    const bool person =
        meaning == SearchQueryMeaning::Person && !std::ranges::any_of(ranked, namesQueryExactly);
    RevealCutoffs cutoffs;
    cutoffs.dropUnrelated = std::ranges::any_of(
        ranked, [](const RankedTitle& title) { return title.tier < kUnrelatedTier; });
    const auto named = std::ranges::count_if(
        ranked, [](const RankedTitle& title) { return title.tier < kSomeWordsTier; });
    cutoffs.dropSomeWords = named >= kEnoughNamed || person;
    cutoffs.keepCredited = person;
    // Counted among what the name rules keep, as the screen would list it.
    RevealCutoffs byName = cutoffs;
    byName.dropArtless = false;
    const auto complete = std::ranges::count_if(ranked, [&byName](const RankedTitle& title) {
        return title.complete && passesCutoffs(title, byName);
    });
    cutoffs.dropArtless = complete >= kEnoughComplete;
    return cutoffs;
}

QList<RankedTitle> rankForReveal(const QList<SearchAnswer>& answers,
                                 const SearchQueryParts& query) {
    // By add-on rank, the order passed in breaking a tie (two catalogs of one add-on).
    QList<int> order(answers.size());
    std::iota(order.begin(), order.end(), 0);
    std::ranges::stable_sort(order, [&answers](int a, int b) {
        return answers.at(a).addonRank < answers.at(b).addonRank;
    });
    qsizetype longest = 0;
    for (const SearchAnswer& answer : answers) {
        longest = std::max(longest, answer.titles.size());
    }
    QList<RankedTitle> merged;
    // Which answers listed each merged title, to count copies once per catalog.
    QList<QSet<int>> listedBy;
    QHash<QString, int> placed;
    const auto claimFor = [&merged, &placed](int index, const QStringList& identities) {
        for (const QString& identity : identities) {
            if (placed.contains(identity)) {
                continue;
            }
            placed.insert(identity, index);
            merged[index].identities.append(identity);
        }
    };
    for (qsizetype position = 0; position < longest; ++position) {
        for (const int answerIndex : order) {
            const SearchAnswer& answer = answers.at(answerIndex);
            if (position >= answer.titles.size()) {
                continue;
            }
            const SearchTitle& listed = answer.titles.at(position);
            if (isProductCodeName(textOf(listed, u"name"_s))) {
                continue;
            }
            const SearchTitle title = withYearOutOfName(listed);
            const QStringList identities = titleIdentities(title);
            std::optional<int> kept;
            for (const QString& identity : identities) {
                const auto found = placed.constFind(identity);
                if (found != placed.constEnd()) {
                    kept = found.value();
                    break;
                }
            }
            if (!kept.has_value()) {
                const int index = static_cast<int>(merged.size());
                RankedTitle fresh =
                    rankOne(title, query, static_cast<int>(position), answer.addonRank);
                fresh.identities.clear();
                merged.append(fresh);
                listedBy.append(QSet<int>{answerIndex});
                claimFor(index, identities);
                continue;
            }
            RankedTitle& entry = merged[*kept];
            entry.title = mergeCopies(entry.title, title);
            QSet<int>& listers = listedBy[*kept];
            if (!listers.contains(answerIndex)) {
                listers.insert(answerIndex);
                entry.copies += 1;
            }
            entry.bestPosition = std::min(entry.bestPosition, static_cast<int>(position));
            entry.addonRank = std::min(entry.addonRank, answer.addonRank);
            claimFor(*kept, identities);
            // A copy that brought a year makes the merged title known by its name and year too.
            claimFor(*kept, titleIdentities(entry.title));
        }
    }
    for (RankedTitle& entry : merged) {
        score(entry, query);
    }
    const bool hasYear = query.year.has_value();
    std::ranges::stable_sort(merged, [hasYear](const RankedTitle& a, const RankedTitle& b) {
        if (a.tier != b.tier) {
            return a.tier < b.tier;
        }
        if (hasYear && a.yearMatches != b.yearMatches) {
            return a.yearMatches;
        }
        if (a.complete != b.complete) {
            return a.complete;
        }
        if (a.copies != b.copies) {
            return a.copies > b.copies;
        }
        if (a.bestPosition != b.bestPosition) {
            return a.bestPosition < b.bestPosition;
        }
        return a.addonRank < b.addonRank;
    });
    return merged;
}

std::optional<int> chooseRevealTopMatch(const QList<RankedTitle>& ranked,
                                        const SearchQueryParts& query) {
    if (ranked.isEmpty() || ranked.first().tier > 1) {
        return std::nullopt;
    }
    if (query.year.has_value() && !ranked.first().yearMatches) {
        return std::nullopt;
    }
    return 0;
}

QStringList revealPosterLinks(const QList<SearchAnswer>& answers, const SearchQueryParts& query,
                              SearchQueryMeaning meaning, int limit) {
    const QList<RankedTitle> ranked = rankForReveal(answers, query);
    const RevealCutoffs cutoffs = computeCutoffs(ranked, meaning);
    QStringList links;
    int shown = 0;
    for (const RankedTitle& entry : ranked) {
        if (shown == limit) {
            break;
        }
        if (!passesCutoffs(entry, cutoffs)) {
            continue;
        }
        shown += 1;
        if (!hasNoPoster(entry.title)) {
            links.append(textOf(entry.title, u"poster"_s));
        }
    }
    return links;
}

RevealDecision decideReveal(int pending, int total, int answeredWithItems, qint64 sinceAskedMs) {
    if (total == 0 || pending == 0) {
        return RevealDecision::Reveal;
    }
    if (sinceAskedMs >= kSearchRevealDeadlineMs && answeredWithItems > 0) {
        return RevealDecision::Reveal;
    }
    return RevealDecision::Wait;
}

void SearchBoard::claim(int slot, const QStringList& identities) {
    for (const QString& identity : identities) {
        if (!slots_.contains(identity)) {
            slots_.insert(identity, slot);
        }
    }
}

std::optional<int> SearchBoard::find(const QStringList& identities) const {
    for (const QString& identity : identities) {
        const auto found = slots_.constFind(identity);
        if (found != slots_.constEnd()) {
            return found.value();
        }
    }
    return std::nullopt;
}

RevealedSet SearchBoard::reveal(const QList<SearchAnswer>& answers, const SearchQueryParts& query,
                                SearchQueryMeaning meaning) {
    query_ = query;
    const QList<RankedTitle> ranked = rankForReveal(answers, query);
    cutoffs_ = computeCutoffs(ranked, meaning);
    QList<RankedTitle> kept;
    for (const RankedTitle& title : ranked) {
        if (passesCutoffs(title, cutoffs_)) {
            kept.append(title);
        }
    }
    const std::optional<int> top = chooseRevealTopMatch(kept, query);
    titles_.clear();
    slots_.clear();
    topMatch_.reset();
    for (int index = 0; index < kept.size(); ++index) {
        const RankedTitle& entry = kept.at(index);
        if (top.has_value() && index == *top) {
            topMatch_ = entry.title;
            claim(kTopMatchSlot, entry.identities);
            continue;
        }
        claim(static_cast<int>(titles_.size()), entry.identities);
        titles_.append(entry.title);
    }
    revealed_ = true;
    return RevealedSet{titles_, topMatch_, cutoffs_};
}

BoardDiff SearchBoard::absorb(const SearchAnswer& late) {
    BoardDiff diff;
    if (!revealed_) {
        return diff;
    }
    const int firstAppend = static_cast<int>(titles_.size());
    for (int position = 0; position < late.titles.size(); ++position) {
        const SearchTitle& listed = late.titles.at(position);
        if (isProductCodeName(textOf(listed, u"name"_s))) {
            continue;
        }
        const SearchTitle title = withYearOutOfName(listed);
        const QStringList identities = titleIdentities(title);
        const std::optional<int> slot = find(identities);
        if (slot.has_value()) {
            claim(*slot, identities);
            const SearchTitle& shown = *slot == kTopMatchSlot ? *topMatch_ : titles_.at(*slot);
            const SearchTitle next = fillMissingDetails(shown, title);
            if (sameDetails(next, shown)) {
                continue;
            }
            if (*slot == kTopMatchSlot) {
                topMatch_ = next;
            } else {
                titles_[*slot] = next;
            }
            claim(*slot, titleIdentities(next));
            if (*slot == kTopMatchSlot) {
                diff.topMatchUpdate = next;
            } else if (*slot >= firstAppend) {
                // Appended by this same answer: still news, as it now reads.
                diff.appends[*slot - firstAppend] = next;
            } else {
                const auto updated = std::ranges::find_if(
                    diff.updates,
                    [&slot](const BoardDiff::Update& entry) { return entry.index == *slot; });
                if (updated != diff.updates.end()) {
                    updated->title = next;
                } else {
                    diff.updates.append(BoardDiff::Update{*slot, next});
                }
            }
            continue;
        }
        const RankedTitle ranked = rankOne(title, query_, position, late.addonRank);
        if (!passesCutoffs(ranked, cutoffs_)) {
            continue;
        }
        claim(static_cast<int>(titles_.size()), ranked.identities);
        diff.appends.append(ranked.title);
        titles_.append(ranked.title);
    }
    return diff;
}

bool SearchBoard::admitPersonWork() {
    if (!revealed_ || cutoffs_.keepCredited) {
        return false;
    }
    const auto namedExactly = [this](const SearchTitle& title) {
        return namesQueryExactly(rankOne(title, query_, 0, 0));
    };
    if ((topMatch_.has_value() && namedExactly(*topMatch_)) ||
        std::ranges::any_of(titles_, namedExactly)) {
        return false;
    }
    cutoffs_.keepCredited = true;
    return true;
}

QStringList searchSuggestions(const QStringList& history, const QString& typed,
                              const QStringList& found, int limit) {
    const QString needle = foldedText(jsTrimmed(typed));
    if (needle.isEmpty()) {
        return {};
    }
    QStringList suggestions;
    for (const QString& term : history) {
        if (suggestions.size() == limit) {
            break;
        }
        const QString candidate = foldedText(term);
        if (candidate != needle && candidate.contains(needle)) {
            suggestions.append(term);
        }
    }
    QStringList offered;
    for (const QString& suggestion : suggestions) {
        offered.append(foldedText(suggestion));
    }
    for (const QString& name : found) {
        if (suggestions.size() >= limit) {
            break;
        }
        const QString trimmed = jsTrimmed(name);
        const QString key = foldedText(trimmed);
        if (key.isEmpty() || key == needle || offered.contains(key)) {
            continue;
        }
        offered.append(key);
        suggestions.append(trimmed);
    }
    return suggestions;
}

QString searchFailureNote(const QStringList& failedAddonNames, int total) {
    if (failedAddonNames.isEmpty()) {
        return {};
    }
    if (failedAddonNames.size() == total) {
        return u"Search could not reach your addons. Check your connection and try again."_s;
    }
    QStringList names;
    for (const QString& name : failedAddonNames) {
        if (!names.contains(name)) {
            names.append(name);
        }
    }
    return u"%1 did not answer, so %2 results are missing."_s.arg(
        names.join(u", "_s), names.size() == 1 ? u"its"_s : u"their"_s);
}

QString searchStillAskingNote(int pending) {
    return u"Still asking %1 more %2…"_s.arg(pending).arg(pending == 1 ? u"catalog"_s
                                                                       : u"catalogs"_s);
}

}  // namespace halo::core
