#include "rules/NextVideo.h"

#include "api/Json.h"

#include <QDateTime>

#include <algorithm>
#include <cstdint>
#include <vector>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

/// Specials (season 0) sort after every regular season: Stremio's convention.
qint64 seasonKey(qint64 season) {
    return season == 0 ? std::numeric_limits<qint64>::max() : season;
}

bool isNumbered(const QJsonObject& video) {
    return json::optionalInteger(video, u"season"_s).has_value() &&
           json::optionalInteger(video, u"episode"_s).has_value();
}

}  // namespace

std::optional<QJsonObject> nextVideo(const QJsonArray& videos, const QString& currentVideoId,
                                     qint64 nowMilliseconds) {
    std::vector<QJsonObject> ordered;
    ordered.reserve(static_cast<std::size_t>(videos.size()));
    for (const QJsonValue& video : videos) {
        ordered.push_back(video.toObject());
    }
    if (std::ranges::all_of(ordered, isNumbered)) {
        std::ranges::stable_sort(ordered, [](const QJsonObject& a, const QJsonObject& b) {
            const qint64 seasonA = seasonKey(*json::optionalInteger(a, u"season"_s));
            const qint64 seasonB = seasonKey(*json::optionalInteger(b, u"season"_s));
            if (seasonA != seasonB) {
                return seasonA < seasonB;
            }
            return *json::optionalInteger(a, u"episode"_s) <
                   *json::optionalInteger(b, u"episode"_s);
        });
    }
    const auto current = std::ranges::find_if(ordered, [&currentVideoId](const QJsonObject& video) {
        return json::optionalString(video, u"id"_s) == currentVideoId;
    });
    if (current == ordered.end() || current + 1 == ordered.end()) {
        return std::nullopt;
    }
    const QJsonObject& next = *(current + 1);
    const std::optional<QString> released = json::optionalString(next, u"released"_s);
    if (released.has_value() && !released->isEmpty()) {
        const QDateTime date = QDateTime::fromString(*released, Qt::ISODateWithMs);
        if (date.isValid() && date.toMSecsSinceEpoch() > nowMilliseconds) {
            return std::nullopt;
        }
    }
    return next;
}

}  // namespace halo::core
