#pragma once

#include <QString>
#include <QStringList>

#include <span>

namespace halo::core {

/// Human-readable labels for the ISO 639-2 codes subtitle add-ons emit, and
/// the rules that match a track's language tag to a preference. The same
/// rules as `packages/core/src/subtitles/languages.ts`, held to the shared
/// cases in `packages/core/test/vectors/languages.json`.

/// One entry of the language pickers: a three-letter code and its label.
struct LanguageOption {
    QString code;
    QString label;
};

/// The label of a code (trimmed, lower-cased), or the given text unchanged
/// when it is not a code in the table.
[[nodiscard]] QString languageLabel(const QString& code);

/// One entry per language for preference pickers, keyed by the 639-2/B code
/// subtitle add-ons actually emit (`ger`, not `deu`).
[[nodiscard]] std::span<const LanguageOption> languageOptions();

/// Whether a track's or subtitle's language tag names the preferred
/// language, however either side spells it: three-letter codes, two-letter
/// codes, tags with a region or script (`en-US`, `zh_Hans`) and full labels.
/// Brazilian Portuguese stays apart from Portuguese.
[[nodiscard]] bool languageMatches(const QString& subtitleLanguage, const QString& preferredCode);

/// Where a track's language tag stands among the languages wanted, most
/// wanted first: the index of the first it matches, or -1 for none. An
/// empty tag matches nothing, and an empty wanted code is skipped.
[[nodiscard]] int languageRank(const QString& language, const QStringList& wanted);

/// The name of the language a tag names, however it is spelled (`en`,
/// `eng`, `en-US`, `English` all give "English"); the tag itself, trimmed,
/// when it is not a language known here. What one row of a track menu is
/// called when it gathers every track in that language.
[[nodiscard]] QString trackLanguageName(const QString& tag);

/// Every code that names the same language as `preferredCode`, the given one
/// first: what a player's own language preference is given so it picks the
/// track however the file tagged it. Empty for an empty code.
[[nodiscard]] QStringList languageCodeVariants(const QString& preferredCode);

}  // namespace halo::core
