#include "rules/PlayerRules.h"

#include <QObject>

#include <array>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

struct Tier {
    qint64 minimumPixels;
    const char16_t* plate;
    const char16_t* tag;
    const char16_t* finish;
};

constexpr std::array kTiers{
    Tier{5'500'000, u"4K", u"UHD", u"gold"},
    Tier{3'000'000, u"1440p", u"QHD", u"silver"},
    Tier{1'400'000, u"1080p", u"FHD", u"silver"},
    Tier{600'000, u"720p", u"HD", u"bronze"},
};

}  // namespace

SubtitleFormat subtitleFormat(const QString& codec) {
    const QString name = codec.toLower();
    if (name == u"ass"_s || name == u"ssa"_s || name == u"ass-text"_s) {
        return SubtitleFormat::Styled;
    }
    if (name == u"subrip"_s || name == u"srt"_s || name == u"webvtt"_s || name == u"vtt"_s ||
        name == u"text"_s) {
        return SubtitleFormat::Text;
    }
    if (name == u"hdmv_pgs_subtitle"_s || name == u"pgssub"_s || name == u"pgs"_s) {
        return SubtitleFormat::Bitmap;
    }
    return SubtitleFormat::Unknown;
}

SubtitleControls subtitleControls(SubtitleFormat format, bool keepTrackStyling) {
    const bool bitmap = format == SubtitleFormat::Bitmap;
    return SubtitleControls{
        .trackStyling = !bitmap && format != SubtitleFormat::Text,
        .looks = !bitmap && !(format == SubtitleFormat::Styled && keepTrackStyling),
    };
}

QString trackStylingNote(SubtitleFormat format, bool keepTrackStyling) {
    switch (format) {
    case SubtitleFormat::Styled:
        return keepTrackStyling
                   ? QObject::tr("Keeping the track's own fonts and positions; only size applies.")
                   : QObject::tr("Overriding the track with the settings here.");
    case SubtitleFormat::Text:
        return QObject::tr("Plain text track: the settings here always apply.");
    case SubtitleFormat::Bitmap:
        return QObject::tr("PGS is rendered images: font, outline and shadow do not apply.");
    case SubtitleFormat::Unknown:
        break;
    }
    return QObject::tr("On, a styled track keeps its own look. A plain text track always follows "
                       "the settings here.");
}

std::optional<QualityMedal> classifyVideoQuality(const DecodedPicture& picture) {
    if (picture.width <= 0 || picture.height <= 0) {
        return std::nullopt;
    }
    const qint64 pixels = static_cast<qint64>(picture.width) * picture.height;
    QualityMedal medal{u"SD"_s, QString(), u"plain"_s};
    for (const Tier& tier : kTiers) {
        if (pixels >= tier.minimumPixels) {
            medal = QualityMedal{QString::fromUtf16(tier.plate), QString::fromUtf16(tier.tag),
                                 QString::fromUtf16(tier.finish)};
            break;
        }
    }
    // Dolby Vision outranks the transfer: its base layer is usually PQ.
    if (picture.dolbyVision) {
        medal.tag = u"DV"_s;
    } else if (picture.gamma == u"pq"_s) {
        medal.tag = u"HDR"_s;
    } else if (picture.gamma == u"hlg"_s) {
        medal.tag = u"HLG"_s;
    }
    return medal;
}

ResumeStep resumeStep(double savedAt, double duration, double position, bool lengthWaitOver) {
    if (savedAt <= kResumeMarginSeconds || position > kResumeMarginSeconds) {
        return ResumeStep::Skip;
    }
    if (duration <= 0.0) {
        return lengthWaitOver ? ResumeStep::Seek : ResumeStep::Wait;
    }
    return savedAt < duration - kResumeMarginSeconds ? ResumeStep::Seek : ResumeStep::Skip;
}

}  // namespace halo::core
