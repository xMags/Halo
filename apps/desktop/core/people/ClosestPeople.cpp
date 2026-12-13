#include "people/ClosestPeople.h"

#include "people/PeopleRows.h"

#include <QSet>
#include <QTimer>

#include <algorithm>
#include <memory>
#include <utility>
#include <vector>

namespace halo::core::people {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

constexpr qsizetype kMaxClosestPeople = 3;

}  // namespace

void closestPeople(PeopleSearchFn search, const QString& query,
                   Reply<std::optional<ClosestPeople>> reply) {
    const QString typed = core::nameKey(query);
    const QStringList searched = core::closestPeopleWords(query);
    if (searched.isEmpty()) {
        QTimer::singleShot(0, [reply = std::move(reply)] { reply(std::optional<ClosestPeople>()); });
        return;
    }
    struct Run {
        std::vector<std::optional<Result<QList<TmdbPersonSummary>>>> answers;
        qsizetype remaining = 0;
        Reply<std::optional<ClosestPeople>> reply;
    };
    auto run = std::make_shared<Run>();
    run->answers.resize(static_cast<std::size_t>(searched.size()));
    run->remaining = searched.size();
    run->reply = std::move(reply);
    const auto settle = [typed](const std::shared_ptr<Run>& r) {
        std::optional<Error> failure;
        bool anyAnswered = false;
        for (const auto& answer : r->answers) {
            if (answer->has_value()) {
                anyAnswered = true;
            } else if (!failure) {
                failure = answer->error();
            }
        }
        if (!anyAnswered && failure) {
            r->reply(std::unexpected(*failure));
            return;
        }
        const int limit = core::allowedDistance(static_cast<int>(typed.size()));
        struct Near {
            TmdbPersonSummary person;
            int distance = 0;
        };
        std::vector<Near> near;
        QSet<qint64> seen;
        for (const auto& answer : r->answers) {
            if (!answer->has_value()) {
                continue;
            }
            for (const TmdbPersonSummary& person : **answer) {
                if (seen.contains(person.tmdbId)) {
                    continue;
                }
                const int distance = core::editDistance(typed, core::nameKey(person.name), limit);
                if (distance <= limit) {
                    seen.insert(person.tmdbId);
                    near.push_back({person, distance});
                }
            }
        }
        std::stable_sort(near.begin(), near.end(), [](const Near& a, const Near& b) {
            if (a.distance != b.distance) {
                return a.distance < b.distance;
            }
            return a.person.popularity > b.person.popularity;
        });
        if (near.empty()) {
            r->reply(std::optional<ClosestPeople>());
            return;
        }
        ClosestPeople closest;
        closest.corrected = near.front().person.name;
        for (const Near& entry : near) {
            if (closest.people.size() >= kMaxClosestPeople) {
                break;
            }
            closest.people.append(entry.person);
        }
        r->reply(std::optional<ClosestPeople>(std::move(closest)));
    };
    for (qsizetype i = 0; i < searched.size(); ++i) {
        search(searched.at(i), [run, i, settle](Result<QList<TmdbPersonSummary>> answer) {
            run->answers[static_cast<std::size_t>(i)] = std::move(answer);
            if (--run->remaining == 0) {
                settle(run);
            }
        });
    }
}

}  // namespace halo::core::people
