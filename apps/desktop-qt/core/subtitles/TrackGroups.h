#pragma once

#include <QList>
#include <QString>
#include <QStringList>

namespace halo::core {

/// What grouping needs of one track: its language tag and whether it is on.
struct LanguageTrack {
    QString language;
    bool selected = false;
};

/// The tracks of one language, as one row of a track menu.
struct LanguageGroup {
    /// The language's name (`trackLanguageName`); empty for tracks with no tag.
    QString name;
    /// Where the language stands among the languages wanted, or -1.
    int rank = -1;
    /// One of its tracks is on.
    bool selected = false;
    /// Indexes into the tracks given, in their order there.
    QList<qsizetype> members;
};

/// The tracks gathered by language, however each is tagged (`en`, `eng` and
/// `English` are one row), in the order a menu lists them: the languages
/// wanted, most wanted first; then the language of the track that is on,
/// when it is not one of those; then the rest by name; tracks with no tag
/// last.
[[nodiscard]] QList<LanguageGroup> groupByLanguage(const QList<LanguageTrack>& tracks,
                                                   const QStringList& wanted);

}  // namespace halo::core
