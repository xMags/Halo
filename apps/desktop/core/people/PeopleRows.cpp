#include "people/PeopleRows.h"

#include "rules/SearchResults.h"

#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <cmath>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

/// The row admits a name holding every word typed: the whole name, its
/// start, or a surname alone ("nolan").
constexpr int kLoosestPersonTier = 3;
constexpr int kExactNameTier = 0;
/// A word shorter than this finds too many people to be worth a search.
constexpr int kMinWordLength = 3;
constexpr int kMaxWordsSearched = 3;

int creditYear(const PersonCredit& credit) {
    static const QRegularExpression fourDigits(u"^\\d{4}\\z"_s);
    return credit.year.has_value() && fourDigits.match(*credit.year).hasMatch()
               ? credit.year->toInt()
               : -1;
}

QString roleOf(FilmographyFilter filter) {
    switch (filter) {
    case FilmographyFilter::Acting:
        return u"cast"_s;
    case FilmographyFilter::Directing:
        return u"director"_s;
    case FilmographyFilter::Writing:
        return u"writer"_s;
    case FilmographyFilter::All:
        break;
    }
    return {};
}

}  // namespace

QString knownForLabel(const QString& department) {
    if (department == u"Acting"_s) {
        return u"Actor"_s;
    }
    if (department == u"Directing"_s) {
        return u"Director"_s;
    }
    if (department == u"Writing"_s) {
        return u"Writer"_s;
    }
    return {};
}

QList<PersonSummary> choosePeopleRow(const QList<PersonSummary>& people, const QString& query,
                                     std::optional<int> bestTitleTier) {
    struct Candidate {
        PersonSummary person;
        int tier;
    };
    const QString trimmed = query.trimmed();
    QList<Candidate> candidates;
    for (const PersonSummary& person : people) {
        const int tier = nameRelevance(person.name, trimmed);
        if (tier > kLoosestPersonTier) {
            continue;
        }
        if (bestTitleTier == kExactNameTier && tier > kExactNameTier) {
            continue;
        }
        candidates.append({person, tier});
    }
    std::ranges::stable_sort(candidates, [](const Candidate& a, const Candidate& b) {
        if (a.tier != b.tier) {
            return a.tier < b.tier;
        }
        return a.person.popularity > b.person.popularity;
    });
    const bool anyPhoto = std::ranges::any_of(candidates, [](const Candidate& candidate) {
        return candidate.person.photo.has_value() && !candidate.person.photo->isEmpty();
    });
    QList<PersonSummary> row;
    for (const Candidate& candidate : candidates) {
        const bool hasPhoto =
            candidate.person.photo.has_value() && !candidate.person.photo->isEmpty();
        if (anyPhoto && !hasPhoto) {
            continue;
        }
        if (row.size() == kPeopleRowLimit) {
            break;
        }
        row.append(candidate.person);
    }
    return row;
}

std::optional<int> bestTitleTier(const QStringList& names, const QString& query, int currentYear) {
    const SearchQueryParts parts = parseSearchQuery(query.trimmed(), currentYear);
    std::optional<int> best;
    for (const QString& name : names) {
        const int tier = std::min(nameRelevance(name, parts.full), nameRelevance(name, parts.name));
        if (!best.has_value() || tier < *best) {
            best = tier;
        }
    }
    return best;
}

std::optional<PersonSummary> exactNamePerson(const QList<PersonSummary>& people,
                                             const QString& name) {
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) {
        return std::nullopt;
    }
    std::optional<PersonSummary> chosen;
    for (const PersonSummary& person : people) {
        if (nameRelevance(person.name, trimmed) != kExactNameTier) {
            continue;
        }
        if (!chosen.has_value() || person.popularity > chosen->popularity) {
            chosen = person;
        }
    }
    return chosen;
}

QList<SearchTitle> creditTitles(const QList<PersonCredit>& credits) {
    static const QRegularExpression imdb(u"^tt\\d+\\z"_s);
    QList<SearchTitle> titles;
    for (const PersonCredit& credit : credits) {
        if (!imdb.match(credit.imdbId).hasMatch() || credit.name.isEmpty() ||
            !isSearchedCatalogType(credit.type)) {
            continue;
        }
        QJsonObject title{{u"id"_s, credit.imdbId},
                          {u"imdb_id"_s, credit.imdbId},
                          {u"type"_s, credit.type},
                          {u"name"_s, credit.name}};
        if (credit.poster.has_value() && !credit.poster->isEmpty()) {
            title.insert(u"poster"_s, *credit.poster);
        }
        if (credit.year.has_value() && !credit.year->isEmpty()) {
            title.insert(u"releaseInfo"_s, *credit.year);
        }
        titles.append(title);
    }
    return titles;
}

QString personRowLine(const PersonSummary& person) {
    const QString label = knownForLabel(person.knownFor);
    const QString titles = person.knownForTitles.join(u", "_s);
    if (!label.isEmpty() && !titles.isEmpty()) {
        return label + u" · "_s + titles;
    }
    return label.isEmpty() ? titles : label;
}

bool hasRole(const PersonCredit& credit, FilmographyFilter filter) {
    return filter == FilmographyFilter::All || credit.roles.contains(roleOf(filter));
}

QList<FilmographyFilter> filmographyFilters(const QList<PersonCredit>& credits) {
    QList<FilmographyFilter> filters{FilmographyFilter::All};
    for (const FilmographyFilter filter :
         {FilmographyFilter::Acting, FilmographyFilter::Directing, FilmographyFilter::Writing}) {
        if (std::ranges::any_of(credits, [filter](const PersonCredit& credit) {
                return hasRole(credit, filter);
            })) {
            filters.append(filter);
        }
    }
    return filters;
}

QList<PersonCredit> filmography(const QList<PersonCredit>& credits, FilmographyFilter filter) {
    QList<PersonCredit> kept;
    for (const PersonCredit& credit : credits) {
        if (hasRole(credit, filter)) {
            kept.append(credit);
        }
    }
    std::ranges::stable_sort(kept, [](const PersonCredit& a, const PersonCredit& b) {
        if (creditYear(a) != creditYear(b)) {
            return creditYear(a) > creditYear(b);
        }
        return a.popularity > b.popularity;
    });
    return kept;
}

QString creditRoleLabel(const QStringList& roles) {
    QStringList labels;
    for (const auto& [role, label] :
         {std::pair{u"cast"_s, u"Actor"_s}, std::pair{u"director"_s, u"Director"_s},
          std::pair{u"writer"_s, u"Writer"_s}}) {
        if (roles.contains(role)) {
            labels.append(label);
        }
    }
    return labels.join(u" · "_s);
}

QString creditLine(const PersonCredit& credit) {
    const QString roles = creditRoleLabel(credit.roles);
    const QString year = credit.year.value_or(QString());
    if (!year.isEmpty() && !roles.isEmpty()) {
        return year + u" · "_s + roles;
    }
    return year.isEmpty() ? roles : year;
}

QString nameKey(const QString& text) {
    const QString decomposed = text.normalized(QString::NormalizationForm_D);
    QString plain;
    for (const QChar character : decomposed) {
        const QChar::Category category = character.category();
        if (category == QChar::Mark_NonSpacing || category == QChar::Mark_SpacingCombining ||
            category == QChar::Mark_Enclosing) {
            continue;
        }
        plain.append(character);
    }
    QString key;
    bool pendingSpace = false;
    for (const QChar character : plain.toLower()) {
        if (character.isLetterOrNumber()) {
            if (pendingSpace && !key.isEmpty()) {
                key.append(u' ');
            }
            pendingSpace = false;
            key.append(character);
        } else {
            pendingSpace = true;
        }
    }
    return key;
}

int allowedDistance(int length) {
    return std::max(1, length / 4);
}

int editDistance(const QString& a, const QString& b, int limit) {
    if (std::abs(static_cast<int>(a.size()) - static_cast<int>(b.size())) > limit) {
        return limit + 1;
    }
    QList<int> previous(b.size() + 1);
    for (int index = 0; index <= b.size(); ++index) {
        previous[index] = index;
    }
    for (int i = 1; i <= a.size(); ++i) {
        QList<int> current{i};
        int best = i;
        for (int j = 1; j <= b.size(); ++j) {
            const int cost = a.at(i - 1) == b.at(j - 1) ? 0 : 1;
            const int value =
                std::min({previous[j] + 1, current[j - 1] + 1, previous[j - 1] + cost});
            current.append(value);
            best = std::min(best, value);
        }
        if (best > limit) {
            return limit + 1;
        }
        previous = current;
    }
    return previous[b.size()];
}

QStringList closestPeopleWords(const QString& query) {
    QStringList words;
    for (const QString& word : nameKey(query).split(u' ')) {
        if (!words.contains(word)) {
            words.append(word);
        }
    }
    if (words.size() < 2) {
        return {};
    }
    QStringList long_;
    for (const QString& word : words) {
        if (word.size() >= kMinWordLength) {
            long_.append(word);
        }
    }
    std::ranges::stable_sort(
        long_, [](const QString& a, const QString& b) { return a.size() > b.size(); });
    return long_.mid(0, kMaxWordsSearched);
}

}  // namespace halo::core
