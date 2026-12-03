#pragma once

#include <QSettings>
#include <QString>

#include <optional>

namespace halo::core {

/// The last subtitle the viewer chose by hand, remembered per video (an exact
/// restore) and per title (so the language carries over to the next episode).
/// Only a choice made by hand is recorded: a default the app applied itself
/// never writes, so a preference cannot reinforce itself until it looks like a
/// choice. Kept on this device only, not synced. The same rules as
/// `subtitleMemory.ts`.
struct SubtitleChoice {
    enum class Kind { Off, Embedded, External };

    Kind kind = Kind::Off;
    /// The language of the choice: the add-on's code for an add-on subtitle,
    /// the track's tag for one inside the file.
    QString language;
    /// Inside the file: the track's exact name, for a restore on the same file
    /// before falling back to the language.
    QString trackName;
    /// An add-on's subtitle: its id, to find the same result again.
    QString subtitleId;
    qint64 updatedAt = 0;

    bool operator==(const SubtitleChoice&) const = default;
};

class SubtitleMemory {
public:
    /// The most choices kept; the oldest go first.
    static constexpr int kMaxEntries = 300;

    explicit SubtitleMemory(QSettings& settings);

    /// The choice for this exact video, else the one for its title.
    [[nodiscard]] std::optional<SubtitleChoice> choice(const QString& videoId,
                                                       const QString& itemId) const;
    /// Records a choice made by hand for both keys.
    void remember(const QString& videoId, const QString& itemId, SubtitleChoice choice);

private:
    QSettings& settings_;
};

}  // namespace halo::core
