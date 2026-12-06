#include "rules/StreamInfo.h"

#include "api/Bounded.h"
#include "api/Json.h"

#include <QRegularExpression>
#include <QSet>

#include <cmath>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;
using Option = QRegularExpression::PatternOption;

/// JavaScript's word boundaries and `\w` are ASCII-only, and so is PCRE's
/// unless Unicode properties are asked for: no option is set for them.
QRegularExpression pattern(const QString& source, QRegularExpression::PatternOptions options =
                                                      QRegularExpression::CaseInsensitiveOption) {
    return QRegularExpression(source, options);
}

bool has(const QRegularExpression& expression, const QString& text) {
    return expression.match(text).hasMatch();
}

const QString kUnnamedFilename = u"Unnamed source"_s;
constexpr int kMaxLanguages = 4;

QString searchText(const QJsonObject& stream) {
    const QJsonObject hints = stream.value(u"behaviorHints"_s).toObject();
    QStringList parts;
    for (const std::optional<QString>& part :
         {json::optionalString(stream, u"name"_s), json::optionalString(stream, u"title"_s),
          json::optionalString(stream, u"description"_s),
          json::optionalString(hints, u"filename"_s)}) {
        if (part.has_value() && !part->isEmpty()) {
            parts.append(*part);
        }
    }
    return parts.join(u'\n');
}

/// Tokens that read as a quality but are not: the DTS-HD audio codec ("HD"
/// would claim 720p) and a `.ts` file extension ending a line ("TS" would
/// claim a telesync).
std::optional<Quality> matchQuality(QString text) {
    static const QRegularExpression lookalikes(
        u"\\bdts[-. ]?hd\\b|\\.ts$"_s,
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::MultilineOption);
    text.replace(lookalikes, u" "_s);
    static const QRegularExpression p2160 = pattern(u"\\b(2160p?|4k|uhd)\\b"_s);
    static const QRegularExpression p1440 = pattern(u"\\b1440p\\b"_s);
    static const QRegularExpression p1080 = pattern(u"\\b1080p?\\b|\\bfullhd\\b"_s);
    static const QRegularExpression p720 = pattern(u"\\b720p?\\b|\\bhd\\b"_s);
    static const QRegularExpression p480 = pattern(u"\\b480p?\\b"_s);
    static const QRegularExpression sd = pattern(u"\\b(sd|cam|ts)\\b"_s);
    if (has(p2160, text)) {
        return Quality::P2160;
    }
    if (has(p1440, text)) {
        return Quality::P1440;
    }
    if (has(p1080, text)) {
        return Quality::P1080;
    }
    if (has(p720, text)) {
        return Quality::P720;
    }
    if (has(p480, text)) {
        return Quality::P480;
    }
    if (has(sd, text)) {
        return Quality::Sd;
    }
    return std::nullopt;
}

std::optional<QString> matchDynamicRange(const QString& text) {
    // Dolby Vision is claimed only on the explicit tokens: a bare "DV" appears
    // in unrelated group names often enough to be untrustworthy.
    static const QRegularExpression dolby = pattern(u"\\b(dolby[ .]?vision|dovi)\\b"_s);
    static const QRegularExpression capitalDv = pattern(u"\\bDV\\b"_s, {});
    static const QRegularExpression hdr10 = pattern(u"\\bhdr10\\+?\\b"_s);
    static const QRegularExpression hlg = pattern(u"\\bhlg\\b"_s);
    static const QRegularExpression hdr = pattern(u"\\bhdr\\b"_s);
    if (has(dolby, text) || has(capitalDv, text)) {
        return u"DV"_s;
    }
    if (has(hdr10, text)) {
        return u"HDR10"_s;
    }
    if (has(hlg, text)) {
        return u"HLG"_s;
    }
    if (has(hdr, text)) {
        return u"HDR"_s;
    }
    return std::nullopt;
}

std::optional<QString> matchCodec(const QString& text) {
    static const QRegularExpression tenBitPattern = pattern(u"\\b10[ .-]?bit\\b"_s);
    static const QRegularExpression hevc = pattern(u"\\b(hevc|h[ .]?265|x265)\\b"_s);
    static const QRegularExpression av1 = pattern(u"\\bav1\\b"_s);
    static const QRegularExpression avc = pattern(u"\\b(avc|h[ .]?264|x264)\\b"_s);
    static const QRegularExpression xvid = pattern(u"\\bxvid\\b"_s);
    const bool tenBit = has(tenBitPattern, text);
    if (has(hevc, text)) {
        return tenBit ? u"HEVC 10-BIT"_s : u"HEVC"_s;
    }
    if (has(av1, text)) {
        return tenBit ? u"AV1 10-BIT"_s : u"AV1"_s;
    }
    if (has(avc, text)) {
        return u"H.264"_s;
    }
    if (has(xvid, text)) {
        return u"XVID"_s;
    }
    return std::nullopt;
}

QString matchChannels(const QString& text, const QString& codec) {
    // No leading \b: the channel count is usually glued to the codec ("DDP5.1").
    static const QRegularExpression channels = pattern(u"([2578])[ .]([01])(?!\\d)"_s, {});
    const QRegularExpressionMatch match = channels.match(text);
    return match.hasMatch() ? u"%1 %2.%3"_s.arg(codec, match.captured(1), match.captured(2))
                            : codec;
}

/// Each codec ends at anything but a letter rather than at a word break: the
/// channel count is usually glued on (`DDP5.1`, `AAC2.0`), and a digit after
/// the name is no break at all. `DD+` is how many releases spell DDP.
std::optional<QString> matchAudio(const QString& text) {
    static const QRegularExpression atmos = pattern(u"\\batmos(?![a-z])"_s);
    static const QRegularExpression trueHd = pattern(u"\\btrue[ .]?hd(?![a-z])"_s);
    static const QRegularExpression dtsHd = pattern(u"\\bdts[ .-]?hd(?![a-z])"_s);
    static const QRegularExpression dts = pattern(u"\\bdts(?![a-z])"_s);
    static const QRegularExpression ddp = pattern(u"\\b(ddp|dd\\+|eac3|e-ac-3)(?![a-z])"_s);
    static const QRegularExpression dd = pattern(u"\\b(dd|ac3)(?![a-z])"_s);
    static const QRegularExpression aac = pattern(u"\\baac(?![a-z])"_s);
    static const QRegularExpression opus = pattern(u"\\bopus(?![a-z])"_s);
    static const QRegularExpression flac = pattern(u"\\bflac(?![a-z])"_s);
    if (has(atmos, text)) {
        return u"ATMOS"_s;
    }
    if (has(trueHd, text)) {
        return u"TRUEHD"_s;
    }
    if (has(dtsHd, text)) {
        return u"DTS-HD"_s;
    }
    if (has(dts, text)) {
        return u"DTS"_s;
    }
    if (has(ddp, text)) {
        return matchChannels(text, u"DDP"_s);
    }
    if (has(dd, text)) {
        return matchChannels(text, u"DD"_s);
    }
    if (has(aac, text)) {
        return matchChannels(text, u"AAC"_s);
    }
    if (has(opus, text)) {
        return u"OPUS"_s;
    }
    if (has(flac, text)) {
        return u"FLAC"_s;
    }
    return std::nullopt;
}

/// Whole bytes. A size read from text ("29.35 GB") multiplies out to a
/// fraction, and an add-on can send one too; anything that counts bytes, such
/// as the download engine, refuses a fraction outright.
std::optional<qint64> wholeBytes(std::optional<double> value) {
    if (!value.has_value() || !std::isfinite(*value) || *value <= 0.0) {
        return std::nullopt;
    }
    return boundedCast<qint64>(std::floor(*value + 0.5));
}

std::optional<double> matchSize(const QString& text) {
    static const QRegularExpression sizePattern =
        pattern(u"(\\d+(?:[.,]\\d+)?)\\s*(GB|GiB|MB|MiB)\\b"_s);
    const QRegularExpressionMatch match = sizePattern.match(text);
    if (!match.hasMatch()) {
        return std::nullopt;
    }
    QString number = match.captured(1);
    number.replace(u',', u'.');
    bool ok = false;
    const double value = number.toDouble(&ok);
    if (!ok || !std::isfinite(value) || value <= 0.0) {
        return std::nullopt;
    }
    const bool gigabytes = match.captured(2).startsWith(u'g', Qt::CaseInsensitive);
    return value * (gigabytes ? 1024.0 * 1024.0 * 1024.0 : 1024.0 * 1024.0);
}

/// Debrid add-ons flag an already-downloaded file with a `+` in their
/// bracketed provider tag (`[RD+]`), a lightning bolt, or the word
/// "cached"/"instant". The bracketed `[RD download]` form is the explicit
/// opposite; a bare "download" anywhere in the text is not, since release
/// names contain it.
std::optional<bool> matchCached(const QString& text) {
    static const QRegularExpression cached =
        pattern(u"\\[\\w{2,3}\\+\\]|\\x{26A1}|\\b(cached|instant)\\b"_s);
    static const QRegularExpression notCached = pattern(u"\\[\\w{2,3}\\s*download\\]"_s);
    if (has(cached, text)) {
        return true;
    }
    if (has(notCached, text)) {
        return false;
    }
    return std::nullopt;
}

QStringList matchLanguages(const QString& text) {
    static const QRegularExpression tokens = pattern(
        u"\\b(ENG|ENGLISH|JPN|JAPANESE|GER|FRE|FRENCH|SPA|SPANISH|ITA|KOR|CHI|HIN|RUS|POR|DUT|NOR|"
        u"SWE|DAN|FIN|POL|TUR|ARA|MULTI|DUAL)\\b"_s);
    QStringList found;
    auto matches = tokens.globalMatch(text);
    while (matches.hasNext()) {
        QString token = matches.next().captured(0).toUpper();
        if (token == u"ENGLISH"_s) {
            token = u"ENG"_s;
        } else if (token == u"JAPANESE"_s) {
            token = u"JPN"_s;
        } else if (token == u"FRENCH"_s) {
            token = u"FRE"_s;
        } else if (token == u"SPANISH"_s) {
            token = u"SPA"_s;
        }
        if (!found.contains(token)) {
            found.append(token);
        }
    }
    return found.mid(0, kMaxLanguages);
}

QString firstLine(const std::optional<QString>& value) {
    if (!value.has_value()) {
        return {};
    }
    static const QRegularExpression lineBreak(u"\r?\n"_s);
    return value->split(lineBreak).value(0).trimmed();
}

/// Everything on the title after the file-name line: seeders, provider,
/// upload age. Emoji are stripped: the design's row is a single quiet line,
/// and add-ons are wildly inconsistent about which pictograms they use.
QString detailLine(const QJsonObject& stream, const QString& filename) {
    const std::optional<QString> title = json::optionalString(stream, u"title"_s);
    const std::optional<QString> description = json::optionalString(stream, u"description"_s);
    const QString raw =
        title.has_value() && !title->isEmpty() ? *title : description.value_or(QString());
    QStringList kept;
    for (const QString& line : raw.split(u'\n')) {
        const QString trimmed = line.trimmed();
        if (!trimmed.isEmpty() && trimmed != filename) {
            kept.append(line);
        }
    }
    QString rest = kept.join(u" · "_s);
    static const QRegularExpression pictographs(u"[\\p{Extended_Pictographic}\\x{FE0F}]"_s,
                                                QRegularExpression::UseUnicodePropertiesOption);
    static const QRegularExpression spaceRuns(u"\\s{2,}"_s,
                                              QRegularExpression::UseUnicodePropertiesOption);
    rest.replace(pictographs, QString());
    rest.replace(spaceRuns, u" "_s);
    return rest.trimmed();
}

}  // namespace

QString qualityName(Quality quality) {
    switch (quality) {
    case Quality::P2160:
        return u"2160p"_s;
    case Quality::P1440:
        return u"1440p"_s;
    case Quality::P1080:
        return u"1080p"_s;
    case Quality::P720:
        return u"720p"_s;
    case Quality::P480:
        return u"480p"_s;
    case Quality::Sd:
        break;
    }
    return u"SD"_s;
}

bool hasIdentifyingFilename(const StreamInfo& info) {
    return !info.filename.isEmpty() && info.filename != kUnnamedFilename;
}

StreamInfo parseStreamInfo(const QJsonObject& stream) {
    const QString text = searchText(stream);
    const QJsonObject hints = stream.value(u"behaviorHints"_s).toObject();

    StreamInfo info;
    const std::optional<QString> hinted = json::optionalString(hints, u"filename"_s);
    if (hinted.has_value() && !hinted->isEmpty()) {
        info.filename = *hinted;
    } else if (const QString title = firstLine(json::optionalString(stream, u"title"_s));
               !title.isEmpty()) {
        info.filename = title;
    } else if (const QString description =
                   firstLine(json::optionalString(stream, u"description"_s));
               !description.isEmpty()) {
        info.filename = description;
    } else if (const QString name = firstLine(json::optionalString(stream, u"name"_s));
               !name.isEmpty()) {
        info.filename = name;
    } else {
        info.filename = kUnnamedFilename;
    }

    info.quality = matchQuality(text);
    info.dynamicRange = matchDynamicRange(text);
    info.codec = matchCodec(text);
    info.audio = matchAudio(text);
    info.sizeBytes = wholeBytes(json::optionalNumber(hints, u"videoSize"_s));
    if (!info.sizeBytes.has_value()) {
        info.sizeBytes = wholeBytes(matchSize(text));
    }
    info.cached = matchCached(text);
    info.languages = matchLanguages(text);
    info.detail = detailLine(stream, info.filename);
    return info;
}

QString qualityTier(const std::optional<Quality>& quality) {
    if (!quality.has_value()) {
        return QString(QChar(0x2014));
    }
    switch (*quality) {
    case Quality::P2160:
        return u"4K"_s;
    case Quality::P1440:
        return u"2K"_s;
    case Quality::P1080:
        return u"FULL HD"_s;
    case Quality::P720:
        return u"HD"_s;
    case Quality::P480:
    case Quality::Sd:
        break;
    }
    return u"SD"_s;
}

std::optional<QString> qualityResolution(const std::optional<Quality>& quality) {
    if (!quality.has_value()) {
        return std::nullopt;
    }
    constexpr QChar kTimes(0x00D7);
    switch (*quality) {
    case Quality::P2160:
        return u"3840 %1 2160"_s.arg(kTimes);
    case Quality::P1440:
        return u"2560 %1 1440"_s.arg(kTimes);
    case Quality::P1080:
        return u"1920 %1 1080"_s.arg(kTimes);
    case Quality::P720:
        return u"1280 %1 720"_s.arg(kTimes);
    case Quality::P480:
        return u"854 %1 480"_s.arg(kTimes);
    case Quality::Sd:
        break;
    }
    return std::nullopt;
}

int qualityRank(const std::optional<Quality>& quality) {
    constexpr int kUnknown = 6;
    return quality.has_value() ? static_cast<int>(*quality) : kUnknown;
}

}  // namespace halo::core
