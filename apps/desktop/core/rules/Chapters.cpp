#include "rules/Chapters.h"

#include <QObject>

#include <algorithm>
#include <cmath>

namespace halo::core {

namespace {

/// What mpv calls a Matroska chapter the file gives no name.
constexpr QLatin1StringView kMpvUnnamed("(unnamed)");

/// Chapters closer together than this are one mark to the eye.
constexpr double kMinimumGapSeconds = 1.0;

}  // namespace

QList<Chapter> usableChapters(QList<Chapter> chapters, double duration) {
    const bool knownLength = std::isfinite(duration) && duration > 0.0;
    chapters.removeIf([knownLength, duration](const Chapter& chapter) {
        return !std::isfinite(chapter.start) || chapter.start < 0.0 ||
               (knownLength && chapter.start >= duration);
    });
    std::ranges::stable_sort(chapters, {}, &Chapter::start);
    QList<Chapter> kept;
    for (Chapter& chapter : chapters) {
        if (!kept.isEmpty() && chapter.start - kept.last().start < kMinimumGapSeconds) {
            continue;
        }
        chapter.title = chapter.title.trimmed();
        if (chapter.title == kMpvUnnamed) {
            chapter.title.clear();
        }
        kept.append(std::move(chapter));
    }
    if (kept.size() < 2) {
        return {};
    }
    for (qsizetype index = 0; index < kept.size(); ++index) {
        if (kept.at(index).title.isEmpty()) {
            kept[index].title = QObject::tr("Chapter %1").arg(index + 1);
        }
    }
    return kept;
}

qsizetype chapterAt(const QList<Chapter>& chapters, double seconds) {
    const auto after = std::ranges::upper_bound(chapters, seconds, {}, &Chapter::start);
    return static_cast<qsizetype>(after - chapters.begin()) - 1;
}

}  // namespace halo::core
