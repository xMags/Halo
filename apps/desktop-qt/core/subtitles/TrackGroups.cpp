#include "subtitles/TrackGroups.h"

#include "subtitles/Languages.h"

#include <QHash>

#include <algorithm>

namespace halo::core {

QList<LanguageGroup> groupByLanguage(const QList<LanguageTrack>& tracks,
                                     const QStringList& wanted) {
    QList<LanguageGroup> groups;
    QHash<QString, qsizetype> byKey;
    for (qsizetype index = 0; index < tracks.size(); ++index) {
        const LanguageTrack& track = tracks.at(index);
        const QString name = track.language.trimmed().isEmpty() ? QString()
                                                                : trackLanguageName(track.language);
        const QString key = name.toLower();
        auto found = byKey.constFind(key);
        if (found == byKey.constEnd()) {
            LanguageGroup group;
            group.name = name;
            group.rank = languageRank(track.language, wanted);
            groups.append(group);
            found = byKey.insert(key, groups.size() - 1);
        }
        LanguageGroup& group = groups[found.value()];
        group.members.append(index);
        group.selected = group.selected || track.selected;
    }
    const auto tier = [](const LanguageGroup& group) {
        if (group.rank >= 0) {
            return 0;
        }
        if (group.name.isEmpty()) {
            return 3;
        }
        return group.selected ? 1 : 2;
    };
    std::ranges::stable_sort(groups, [&tier](const LanguageGroup& a, const LanguageGroup& b) {
        if (tier(a) != tier(b)) {
            return tier(a) < tier(b);
        }
        if (a.rank != b.rank) {
            return a.rank < b.rank;
        }
        return QString::localeAwareCompare(a.name, b.name) < 0;
    });
    return groups;
}

}  // namespace halo::core
