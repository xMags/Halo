#include "subtitles/SubtitleLook.h"

#include <QJsonValue>

#include <algorithm>
#include <cmath>

namespace halo::core {

int subtitleColorIndex(const QJsonObject& settings) {
    const QString name = settings.value(QStringLiteral("subtitleColor")).toString();
    for (std::size_t index = 0; index < kSubtitleColors.size(); ++index) {
        if (name == QLatin1StringView(kSubtitleColors.at(index).name)) {
            return static_cast<int>(index);
        }
    }
    return 0;
}

int subtitleRaise(const QJsonObject& settings) {
    const double raw = settings.value(QStringLiteral("subtitlePositionPercent")).toDouble(0.0);
    if (!std::isfinite(raw)) {
        return 0;
    }
    return std::clamp(static_cast<int>(std::lround(raw)), 0, kMaxSubtitleRaise);
}

bool subtitleBackground(const QJsonObject& settings) {
    return settings.value(QStringLiteral("subtitleBackground")).toBool(false);
}

}  // namespace halo::core
