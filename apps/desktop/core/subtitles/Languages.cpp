#include "subtitles/Languages.h"

#include <QHash>

#include <algorithm>
#include <array>
#include <utility>
#include <vector>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_L1;
using Qt::Literals::StringLiterals::operator""_s;

struct Label {
    QLatin1StringView code;
    QLatin1StringView label;
};

/// In the table's order, which the variants follow.
constexpr std::array kLabels = {
    Label{"ara"_L1, "Arabic"_L1},     Label{"ben"_L1, "Bengali"_L1},
    Label{"bul"_L1, "Bulgarian"_L1},
    Label{"chi"_L1, "Chinese"_L1},    Label{"zho"_L1, "Chinese"_L1},
    Label{"cze"_L1, "Czech"_L1},      Label{"ces"_L1, "Czech"_L1},
    Label{"dan"_L1, "Danish"_L1},     Label{"dut"_L1, "Dutch"_L1},
    Label{"nld"_L1, "Dutch"_L1},      Label{"eng"_L1, "English"_L1},
    Label{"est"_L1, "Estonian"_L1},   Label{"fin"_L1, "Finnish"_L1},
    Label{"fre"_L1, "French"_L1},     Label{"fra"_L1, "French"_L1},
    Label{"ger"_L1, "German"_L1},     Label{"deu"_L1, "German"_L1},
    Label{"gre"_L1, "Greek"_L1},      Label{"ell"_L1, "Greek"_L1},
    Label{"heb"_L1, "Hebrew"_L1},     Label{"hin"_L1, "Hindi"_L1},
    Label{"hrv"_L1, "Croatian"_L1},   Label{"hun"_L1, "Hungarian"_L1},
    Label{"ind"_L1, "Indonesian"_L1}, Label{"ita"_L1, "Italian"_L1},
    Label{"jpn"_L1, "Japanese"_L1},   Label{"kor"_L1, "Korean"_L1},
    Label{"lav"_L1, "Latvian"_L1},    Label{"lit"_L1, "Lithuanian"_L1},
    Label{"may"_L1, "Malay"_L1},      Label{"msa"_L1, "Malay"_L1},
    Label{"nor"_L1, "Norwegian"_L1},  Label{"per"_L1, "Persian"_L1},
    Label{"fas"_L1, "Persian"_L1},    Label{"pol"_L1, "Polish"_L1},
    Label{"por"_L1, "Portuguese"_L1}, Label{"pob"_L1, "Portuguese (BR)"_L1},
    Label{"rum"_L1, "Romanian"_L1},   Label{"ron"_L1, "Romanian"_L1},
    Label{"rus"_L1, "Russian"_L1},    Label{"slo"_L1, "Slovak"_L1},
    Label{"slk"_L1, "Slovak"_L1},     Label{"slv"_L1, "Slovenian"_L1},
    Label{"spa"_L1, "Spanish"_L1},    Label{"srp"_L1, "Serbian"_L1},
    Label{"swe"_L1, "Swedish"_L1},    Label{"tha"_L1, "Thai"_L1},
    Label{"tur"_L1, "Turkish"_L1},    Label{"ukr"_L1, "Ukrainian"_L1},
    Label{"vie"_L1, "Vietnamese"_L1},
    Label{"guj"_L1, "Gujarati"_L1},
    Label{"kan"_L1, "Kannada"_L1},
    Label{"mal"_L1, "Malayalam"_L1},
    Label{"mar"_L1, "Marathi"_L1},
    Label{"pan"_L1, "Punjabi"_L1},
    Label{"tam"_L1, "Tamil"_L1},
    Label{"tel"_L1, "Telugu"_L1},
    Label{"urd"_L1, "Urdu"_L1},
};

constexpr std::array kOptionCodes = {
    "eng"_L1, "spa"_L1, "por"_L1, "pob"_L1, "fre"_L1, "ger"_L1, "ita"_L1, "dut"_L1,
    "pol"_L1, "rus"_L1, "ukr"_L1, "swe"_L1, "nor"_L1, "dan"_L1, "fin"_L1, "cze"_L1,
    "slo"_L1, "slv"_L1, "hrv"_L1, "srp"_L1, "hun"_L1, "rum"_L1, "bul"_L1, "gre"_L1,
    "tur"_L1, "ara"_L1, "heb"_L1, "per"_L1, "hin"_L1, "ben"_L1, "tha"_L1, "vie"_L1, "ind"_L1,
    "may"_L1, "chi"_L1, "jpn"_L1, "kor"_L1, "est"_L1, "lav"_L1, "lit"_L1,
};

/// Two-letter (ISO 639-1) codes by the three-letter code they stand for.
/// Files and add-ons tag tracks either way: Matroska's newer language tag is
/// `en` or `en-US` where the older one is `eng`.
constexpr std::array<std::pair<QLatin1StringView, QLatin1StringView>, 48> kTwoLetter = {{
    {"ar"_L1, "ara"_L1}, {"bn"_L1, "ben"_L1}, {"bg"_L1, "bul"_L1}, {"zh"_L1, "chi"_L1}, {"cs"_L1, "cze"_L1},
    {"da"_L1, "dan"_L1}, {"nl"_L1, "dut"_L1}, {"en"_L1, "eng"_L1}, {"et"_L1, "est"_L1},
    {"fi"_L1, "fin"_L1}, {"fr"_L1, "fre"_L1}, {"de"_L1, "ger"_L1}, {"el"_L1, "gre"_L1},
    {"he"_L1, "heb"_L1}, {"hi"_L1, "hin"_L1}, {"hr"_L1, "hrv"_L1}, {"hu"_L1, "hun"_L1},
    {"id"_L1, "ind"_L1}, {"it"_L1, "ita"_L1}, {"ja"_L1, "jpn"_L1}, {"ko"_L1, "kor"_L1},
    {"lv"_L1, "lav"_L1}, {"lt"_L1, "lit"_L1}, {"ms"_L1, "may"_L1}, {"no"_L1, "nor"_L1},
    {"nb"_L1, "nor"_L1}, {"fa"_L1, "per"_L1}, {"pl"_L1, "pol"_L1}, {"pt"_L1, "por"_L1},
    {"ro"_L1, "rum"_L1}, {"ru"_L1, "rus"_L1}, {"sk"_L1, "slo"_L1}, {"sl"_L1, "slv"_L1},
    {"es"_L1, "spa"_L1}, {"sr"_L1, "srp"_L1}, {"sv"_L1, "swe"_L1}, {"th"_L1, "tha"_L1},
    {"tr"_L1, "tur"_L1}, {"uk"_L1, "ukr"_L1}, {"vi"_L1, "vie"_L1},
    {"gu"_L1, "guj"_L1}, {"kn"_L1, "kan"_L1}, {"ml"_L1, "mal"_L1}, {"mr"_L1, "mar"_L1},
    {"pa"_L1, "pan"_L1}, {"ta"_L1, "tam"_L1}, {"te"_L1, "tel"_L1}, {"ur"_L1, "urd"_L1},
}};

/// The table's label of a (lower-case) code.
QString findLabel(const QString& code) {
    for (const Label& entry : kLabels) {
        if (code == entry.code) {
            return entry.label;
        }
    }
    return {};
}

QString findThreeLetter(const QString& twoLetter) {
    for (const auto& [two, three] : kTwoLetter) {
        if (twoLetter == two) {
            return three;
        }
    }
    return {};
}

/// This table's label of the language a tag names, or empty when the tag
/// names none known here.
QString identityLabel(const QString& normalized) {
    if (normalized == "pt-br"_L1) {
        return findLabel(u"pob"_s);
    }
    const QString primary = normalized.section(u'-', 0, 0);
    const QString mapped = findThreeLetter(primary);
    const QString code = mapped.isEmpty() ? primary : mapped;
    if (const QString byTag = findLabel(normalized); !byTag.isEmpty()) {
        return byTag;
    }
    return findLabel(code);
}

QString normalizedTag(const QString& tag) {
    QString normalized = tag.trimmed().toLower();
    normalized.replace(u'_', u'-');
    return normalized;
}

/// The language a tag names, as this table's label (lower-cased), or the tag
/// itself when it is not a language known here.
QString languageIdentity(const QString& tag) {
    const QString normalized = normalizedTag(tag);
    const QString label = identityLabel(normalized);
    return label.isEmpty() ? normalized : label.toLower();
}

}  // namespace

QString languageLabel(const QString& code) {
    const QString label = findLabel(code.trimmed().toLower());
    return label.isEmpty() ? code : label;
}

QString trackLanguageName(const QString& tag) {
    const QString label = identityLabel(normalizedTag(tag));
    if (!label.isEmpty()) {
        return label;
    }
    // A full name ("English") is matched by the table's labels too.
    const QString identity = languageIdentity(tag);
    for (const LanguageOption& option : languageOptions()) {
        if (option.label.compare(identity, Qt::CaseInsensitive) == 0) {
            return option.label;
        }
    }
    return tag.trimmed();
}

std::span<const LanguageOption> languageOptions() {
    static const std::vector<LanguageOption> options = [] {
        std::vector<LanguageOption> built;
        built.reserve(kOptionCodes.size());
        for (const QLatin1StringView code : kOptionCodes) {
            built.push_back({QString(code), findLabel(QString(code))});
        }
        return built;
    }();
    return options;
}

bool languageMatches(const QString& subtitleLanguage, const QString& preferredCode) {
    return languageIdentity(subtitleLanguage) == languageIdentity(preferredCode);
}

int languageRank(const QString& language, const QStringList& wanted) {
    if (language.trimmed().isEmpty()) {
        return -1;
    }
    for (qsizetype index = 0; index < wanted.size(); ++index) {
        if (!wanted.at(index).isEmpty() && languageMatches(language, wanted.at(index))) {
            return static_cast<int>(index);
        }
    }
    return -1;
}

QStringList languageCodeVariants(const QString& preferredCode) {
    const QString given = preferredCode.trimmed().toLower();
    if (given.isEmpty()) {
        return {};
    }
    const QString identity = languageIdentity(given);
    QStringList variants{given};
    const auto add = [&variants](const QString& code) {
        if (!variants.contains(code)) {
            variants.append(code);
        }
    };
    QStringList threeLetter;
    for (const Label& entry : kLabels) {
        if (QString(entry.label).toLower() == identity) {
            threeLetter.append(QString(entry.code));
        }
    }
    for (const QString& code : threeLetter) {
        add(code);
    }
    if (identity == "portuguese (br)"_L1) {
        add(u"pt-br"_s);
    }
    for (const auto& [two, three] : kTwoLetter) {
        if (threeLetter.contains(QString(three))) {
            add(QString(two));
        }
    }
    return variants;
}

}  // namespace halo::core
