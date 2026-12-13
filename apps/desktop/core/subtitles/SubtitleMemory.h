#pragma once

#include <QList>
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
    /// An add-on's subtitle: its `addonSubtitleKey`, to find the same result
    /// again. Choices remembered before that key hold the add-on's id alone.
    QString subtitleId;
    qint64 updatedAt = 0;

    bool operator==(const SubtitleChoice&) const = default;
};

/// One subtitle an add-on offers: the add-on, and the id it gave the subtitle.
struct OfferedSubtitle {
    QString addonId;
    QString id;
};

/// What tells an add-on's subtitle apart. Each add-on picks its own ids, so
/// two of them can give the same id to different subtitles.
[[nodiscard]] QString addonSubtitleKey(const OfferedSubtitle& subtitle);

/// Which of `offered` the remembered `subtitleId` names: the one with that
/// key, else, for a choice remembered as a bare id, the only one with that id.
/// None when nothing matches, or a bare id matches more than one.
[[nodiscard]] std::optional<qsizetype> findRememberedSubtitle(
    const QString& subtitleId, const QList<OfferedSubtitle>& offered);

/// A subtitle track inside the file: mpv's id, its language tag and its name.
struct FileSubtitle {
    int id = 0;
    QString language;
    QString name;
};

/// Which of the file's own subtitles an `Embedded` choice names: the one with
/// its name in its language, else the first in its language. A name alone
/// ("Full", "Forced") is shared across languages, so it never picks a track
/// in another language. None when nothing fits.
[[nodiscard]] std::optional<int> findRememberedFileSubtitle(const SubtitleChoice& choice,
                                                            const QList<FileSubtitle>& tracks);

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
