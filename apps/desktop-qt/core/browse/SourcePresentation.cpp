#include "browse/SourcePresentation.h"

#include <QRegularExpression>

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
    QString plate = u"—"_s;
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

}  // namespace halo::core
