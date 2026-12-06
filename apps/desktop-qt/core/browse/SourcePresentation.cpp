#include "browse/SourcePresentation.h"

#include <QRegularExpression>

#include <algorithm>
#include <cmath>

namespace halo::core {

namespace {
using Qt::Literals::StringLiterals::operator""_s;
}

QualityTier tierOf(const std::optional<Quality>& quality) {
    if (!quality.has_value()) {
        return QualityTier::Lower;
    }
    switch (*quality) {
    case Quality::P2160:
        return QualityTier::UltraHd;
    case Quality::P1440:
    case Quality::P1080:
        return QualityTier::FullHd;
    case Quality::P720:
        return QualityTier::Hd;
    case Quality::P480:
    case Quality::Sd:
        break;
    }
    return QualityTier::Lower;
}

QString tierLabel(QualityTier tier) {
    switch (tier) {
    case QualityTier::UltraHd:
        return u"4K"_s;
    case QualityTier::FullHd:
        return u"Full HD"_s;
    case QualityTier::Hd:
        return u"HD"_s;
    case QualityTier::Lower:
        break;
    }
    return u"Lower"_s;
}

Medal medalFor(const std::optional<Quality>& quality, const std::optional<QString>& dynamicRange) {
    const QualityTier tier = tierOf(quality);
    // A source whose resolution could not be read says so in words: a dash
    // read as an empty badge.
    QString plate = u"Other"_s;
    if (quality.has_value()) {
        plate = *quality == Quality::P2160 ? u"4K"_s : qualityName(*quality);
    }
    std::optional<QString> tag;
    if (dynamicRange == u"DV"_s) {
        tag = u"DV"_s;
    } else if (dynamicRange.has_value() && !dynamicRange->isEmpty() && *dynamicRange != u"SDR"_s) {
        tag = u"HDR"_s;
    } else if (quality == Quality::P1440) {
        tag = u"QHD"_s;
    } else if (tier == QualityTier::UltraHd) {
        tag = u"UHD"_s;
    } else if (tier == QualityTier::FullHd) {
        tag = u"FHD"_s;
    } else if (tier == QualityTier::Hd) {
        tag = u"HD"_s;
    }
    static constexpr MedalFinish finishes[] = {MedalFinish::Gold, MedalFinish::Silver,
                                               MedalFinish::Bronze, MedalFinish::Plain};
    return {plate, tag, finishes[static_cast<int>(tier)]};
}

QString finishName(MedalFinish finish) {
    switch (finish) {
    case MedalFinish::Gold:
        return u"gold"_s;
    case MedalFinish::Silver:
        return u"silver"_s;
    case MedalFinish::Bronze:
        return u"bronze"_s;
    case MedalFinish::Plain:
        break;
    }
    return u"plain"_s;
}

SourceStatus statusOf(const StreamInfo& info) {
    if (!info.cached.has_value()) {
        return SourceStatus::Unknown;
    }
    return *info.cached ? SourceStatus::Instant : SourceStatus::Uncached;
}

StartSpeed speedOf(SourceStatus status) {
    if (status == SourceStatus::Instant) {
        return StartSpeed::Immediate;
    }
    return status == SourceStatus::Caching ? StartSpeed::ShortWait : StartSpeed::NeedsDownload;
}

QString statusLabel(SourceStatus status) {
    switch (status) {
    case SourceStatus::Instant:
        return QObject::tr("Plays instantly");
    case SourceStatus::Caching:
        return QObject::tr("Ready in about a minute");
    case SourceStatus::Uncached:
        return QObject::tr("Downloads before it plays");
    case SourceStatus::Unknown:
        break;
    }
    // Not the same report as "not cached", but the same wait for the viewer.
    return QObject::tr("May download before it plays");
}

QString formatStreamSize(const std::optional<qint64>& bytes) {
    if (!bytes.has_value()) {
        return kNotParsed;
    }
    const double gib = static_cast<double>(*bytes) / (1024.0 * 1024.0 * 1024.0);
    return QString::number(gib, 'f', gib >= 10 ? 1 : 2) + u" GB"_s;
}

QString bitrateWarning(SourceFit fit) {
    return fit == SourceFit::OverBudget ? QObject::tr("May buffer on this connection") : QString();
}

QString metaLine(const StreamInfo& info) {
    QStringList parts;
    for (const std::optional<QString>& part : {info.codec, info.audio}) {
        if (part.has_value() && !part->isEmpty()) {
            parts.append(part->toUpper());
        }
    }
    if (info.sizeBytes.has_value()) {
        parts.append(formatStreamSize(info.sizeBytes).toUpper());
    }
    return parts.join(u" · "_s);
}

QString sanitizeAddonName(const std::optional<QString>& name) {
    const QString fallback = QObject::tr("An addon");
    if (!name.has_value()) {
        return fallback;
    }
    QString cleaned;
    for (const QChar character : *name) {
        if (character.unicode() >= 0x20 && character.unicode() != 0x7f) {
            cleaned.append(character);
        }
    }
    cleaned = cleaned.trimmed();
    static const QRegularExpression opaque(u"[A-Za-z0-9_-]{32,}"_s);
    if (cleaned.isEmpty() || cleaned.contains(u"://"_s) || cleaned.contains(u'/') ||
        cleaned.contains(u'\\') || opaque.match(cleaned).hasMatch()) {
        return fallback;
    }
    return cleaned;
}

namespace {

struct LanguageTag {
    const char16_t* tag;
    const char16_t* name;
};

constexpr LanguageTag kLanguageTags[] = {
    {u"ENG", u"English"},
    {u"JPN", u"Japanese"},
    {u"GER", u"German"},
    {u"FRE", u"French"},
    {u"SPA", u"Spanish"},
    {u"ITA", u"Italian"},
    {u"KOR", u"Korean"},
    {u"CHI", u"Chinese"},
    {u"HIN", u"Hindi"},
    {u"RUS", u"Russian"},
    {u"POR", u"Portuguese"},
    {u"DUT", u"Dutch"},
    {u"NOR", u"Norwegian"},
    {u"SWE", u"Swedish"},
    {u"DAN", u"Danish"},
    {u"FIN", u"Finnish"},
    {u"POL", u"Polish"},
    {u"TUR", u"Turkish"},
    {u"ARA", u"Arabic"},
    {u"MULTI", u"several languages"},
    {u"DUAL", u"two languages"},
    // Add-ons are not consistent about which three-letter spelling they send.
    {u"DEU", u"German"},
    {u"FRA", u"French"},
    {u"ZHO", u"Chinese"},
    {u"NLD", u"Dutch"},
    {u"CES", u"Czech"},
    {u"CZE", u"Czech"},
    {u"ELL", u"Greek"},
    {u"GRE", u"Greek"},
    {u"RON", u"Romanian"},
    {u"RUM", u"Romanian"},
    {u"SLK", u"Slovak"},
    {u"SLO", u"Slovak"},
    {u"EN", u"English"},
    {u"JA", u"Japanese"},
    {u"DE", u"German"},
    {u"FR", u"French"},
    {u"ES", u"Spanish"},
    {u"IT", u"Italian"},
    {u"KO", u"Korean"},
    {u"ZH", u"Chinese"},
    {u"HI", u"Hindi"},
    {u"RU", u"Russian"},
    {u"PT", u"Portuguese"},
    {u"NL", u"Dutch"},
};

/// Never cast: a size or a length from an add-on can make this any number.
QString whole(double value) {
    return QString::number(std::round(value), 'f', 0);
}

QString dimensions(QualityTier tier, const std::optional<Quality>& quality) {
    if (quality == Quality::P1440) {
        return u"2560 \u00D7 1440"_s;
    }
    if (quality == Quality::P480) {
        return u"854 \u00D7 480"_s;
    }
    switch (tier) {
    case QualityTier::UltraHd:
        return u"3840 \u00D7 2160"_s;
    case QualityTier::FullHd:
        return u"1920 \u00D7 1080"_s;
    case QualityTier::Hd:
        return u"1280 \u00D7 720"_s;
    case QualityTier::Lower:
        break;
    }
    return {};
}

QString codecName(const std::optional<QString>& codec) {
    if (!codec.has_value() || codec->isEmpty() || *codec == kNotParsed) {
        return {};
    }
    if (*codec == u"HEVC"_s) {
        return u"H.265"_s;
    }
    if (*codec == u"HEVC 10-BIT"_s) {
        return u"H.265 10-bit"_s;
    }
    if (*codec == u"AV1 10-BIT"_s) {
        return u"AV1 10-bit"_s;
    }
    if (*codec == u"XVID"_s) {
        return u"Xvid"_s;
    }
    return *codec;
}

QString rangeDetail(const QString& range) {
    if (range == u"DV"_s) {
        return u"Dolby Vision"_s;
    }
    if (range == u"HLG"_s) {
        return u"HLG"_s;
    }
    if (range == u"HDR10"_s) {
        return u"HDR10"_s;
    }
    return u"HDR"_s;
}

QString soundDetail(const std::optional<QString>& audio) {
    if (!audio.has_value() || audio->isEmpty() || *audio == kNotParsed) {
        return {};
    }
    const QString text = audio->toUpper();
    if (text == u"ATMOS"_s) {
        return u"Dolby Atmos"_s;
    }
    if (text == u"TRUEHD"_s) {
        return u"Dolby TrueHD"_s;
    }
    if (text == u"DTS-HD"_s) {
        return u"DTS-HD"_s;
    }
    if (text == u"DTS"_s) {
        return u"DTS"_s;
    }
    const qsizetype space = text.indexOf(u' ');
    if (space != -1) {
        const QString channels = text.mid(space + 1);
        return channels == u"2.0"_s ? u"Stereo"_s : u"Surround "_s + channels;
    }
    return u"Stereo"_s;
}

}  // namespace

QString languageName(const QString& code) {
    const QString upper = code.toUpper();
    for (const LanguageTag& entry : kLanguageTags) {
        if (upper == QString::fromUtf16(entry.tag)) {
            return QString::fromUtf16(entry.name);
        }
    }
    return code;
}

SourceDetails detailsFor(const StreamInfo& info, const QStringList& subtitleLanguages,
                         const QString& provider, double neededMbps, double lineMbps) {
    const QString separator = u" \u00B7 "_s;
    const QString hdr = info.dynamicRange.has_value() && *info.dynamicRange != u"SDR"_s &&
                                *info.dynamicRange != kNotParsed
                            ? rangeDetail(*info.dynamicRange)
                            : QString();
    const QStringList picture{dimensions(tierOf(info.quality), info.quality), hdr,
                              codecName(info.codec)};
    QStringList spoken;
    for (const QString& token : info.languages) {
        if (token != kNotParsed) {
            spoken.append(languageName(token));
        }
    }
    const QStringList sound{soundDetail(info.audio), spoken.join(u", "_s)};
    QStringList subtitles;
    for (const QString& code : subtitleLanguages) {
        subtitles.append(languageName(code));
    }

    SourceDetails details;
    const auto add = [&details, &separator](const QString& label, const QStringList& parts) {
        QStringList kept;
        for (const QString& part : parts) {
            if (!part.isEmpty()) {
                kept.append(part);
            }
        }
        if (!kept.isEmpty()) {
            details.rows.append({label, kept.join(separator)});
        }
    };
    add(u"Picture"_s, picture);
    add(u"Sound"_s, sound);
    // Subtitles are the one fact whose absence is worth saying: it decides a pick.
    add(u"Subtitles"_s, {subtitles.isEmpty() ? u"None"_s : subtitles.join(u", "_s)});

    switch (statusOf(info)) {
    case SourceStatus::Instant:
        details.cacheLabel = u"Cached"_s;
        details.cacheGood = true;
        break;
    case SourceStatus::Caching:
        details.cacheLabel = u"Caching now"_s;
        break;
    case SourceStatus::Uncached:
        details.cacheLabel = u"Not cached"_s;
        break;
    case SourceStatus::Unknown:
        break;
    }
    details.provider = provider.isEmpty() ? u"An addon"_s : provider;
    if (neededMbps > 0.0) {
        Bandwidth bandwidth;
        bandwidth.label = whole(neededMbps) + u" Mbps"_s;
        if (lineMbps > 0.0) {
            bandwidth.note = u"%1% of your %2 Mbps line"_s.arg(whole(neededMbps / lineMbps * 100.0),
                                                               whole(lineMbps));
            // Measured against the viewer's own line, the only scale that decides anything.
            bandwidth.fraction = std::min(1.0, neededMbps / lineMbps);
        }
        details.bandwidth = bandwidth;
    }
    return details;
}

}  // namespace halo::core
