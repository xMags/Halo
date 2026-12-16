#include "mpv/DecoderMemory.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>

#include <algorithm>
#include <utility>

namespace halo::mpv {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

constexpr int kFormat = 1;
constexpr qint64 kDayMs = 24LL * 60 * 60 * 1000;
/// More codecs than FFmpeg decodes in hardware: a store with more is not ours.
constexpr qsizetype kMaxEntries = 64;

/// An FFmpeg codec name, or `kAnyCodec`.
bool usableCodec(const QString& codec) {
    if (codec == QLatin1StringView(DecoderMemory::kAnyCodec)) {
        return true;
    }
    if (codec.isEmpty() || codec.size() > 32) {
        return false;
    }
    return std::all_of(codec.cbegin(), codec.cend(), [](QChar c) {
        return (c >= u'a' && c <= u'z') || (c >= u'0' && c <= u'9') || c == u'_';
    });
}

QString codecOrAny(const QString& codec) {
    return usableCodec(codec) ? codec : QString::fromLatin1(DecoderMemory::kAnyCodec);
}

}  // namespace

DecoderMemory::DecoderMemory(const QString& appVersion, const QByteArray& stored,
                             std::function<void(const QByteArray&)> persist, QObject* parent)
    : QObject(parent), appVersion_(appVersion), persist_(std::move(persist)) {
    const QJsonObject root = QJsonDocument::fromJson(stored).object();
    if (root.value(u"format"_s).toInt() != kFormat) {
        return;
    }
    // An attempt left open counts whatever version made it: the crash it
    // stands for happened on this machine.
    const QString attempt = root.value(u"attempt"_s).toString();
    if (usableCodec(attempt)) {
        attempt_ = attempt;
    }
    // Another version's failures are forgotten: it may decode differently.
    if (root.value(u"app"_s).toString() != appVersion_) {
        return;
    }
    const QJsonObject failures = root.value(u"failures"_s).toObject();
    for (auto it = failures.begin(); it != failures.end() && failures_.size() < kMaxEntries; ++it) {
        const qint64 when = it.value().toInteger(-1);
        if (usableCodec(it.key()) && when > 0) {
            failures_.insert(it.key(), when);
        }
    }
    const QJsonObject strikes = root.value(u"strikes"_s).toObject();
    for (auto it = strikes.begin(); it != strikes.end() && strikes_.size() < kMaxEntries; ++it) {
        const int count = it.value().toInt(0);
        if (usableCodec(it.key()) && count > 0 && count < kStrikesToBlock) {
            strikes_.insert(it.key(), count);
        }
    }
}

bool DecoderMemory::expired(qint64 recordedMs, qint64 nowMs) const {
    // A clock set back puts a failure in the future: it stays until the
    // clock passes it again, which is no worse than the full term.
    return nowMs - recordedMs >= kForgetAfterDays * kDayMs;
}

QStringList DecoderMemory::blockedCodecs(qint64 nowMs) const {
    QStringList codecs;
    for (auto it = failures_.cbegin(); it != failures_.cend(); ++it) {
        if (!expired(it.value(), nowMs)) {
            codecs.append(it.key());
        }
    }
    if (codecs.contains(QLatin1StringView(kAnyCodec))) {
        return {QString::fromLatin1(kAnyCodec)};
    }
    codecs.sort();
    return codecs;
}

void DecoderMemory::recordFailure(const QString& codec, qint64 nowMs) {
    const QString key = codecOrAny(codec);
    if (failures_.size() < kMaxEntries || failures_.contains(key)) {
        failures_.insert(key, nowMs);
    }
    strikes_.remove(key);
    attempt_.clear();
    save();
    emit changed();
}

void DecoderMemory::beginAttempt(const QString& codec) {
    attempt_ = codecOrAny(codec);
    save();
}

void DecoderMemory::noteAttemptCodec(const QString& codec) {
    if (attempt_.isEmpty() || !usableCodec(codec) || attempt_ == codec) {
        return;
    }
    attempt_ = codec;
    save();
}

void DecoderMemory::attemptSucceeded() {
    if (attempt_.isEmpty()) {
        return;
    }
    // A decoder that ran this long on its codec clears that codec, and the
    // unknown-codec count: whatever ended those runs, it was not this.
    strikes_.remove(attempt_);
    strikes_.remove(QString::fromLatin1(kAnyCodec));
    attempt_.clear();
    save();
}

void DecoderMemory::endAttempt() {
    if (attempt_.isEmpty()) {
        return;
    }
    attempt_.clear();
    save();
}

void DecoderMemory::recoverInterrupted(qint64 nowMs) {
    if (attempt_.isEmpty()) {
        return;
    }
    const QString codec = std::exchange(attempt_, QString());
    const int strikes = strikes_.value(codec) + 1;
    if (strikes >= kStrikesToBlock) {
        recordFailure(codec, nowMs);
        return;
    }
    if (strikes_.size() < kMaxEntries || strikes_.contains(codec)) {
        strikes_.insert(codec, strikes);
    }
    save();
}

void DecoderMemory::forget() {
    if (failures_.isEmpty() && strikes_.isEmpty()) {
        return;
    }
    failures_.clear();
    strikes_.clear();
    save();
    emit changed();
}

QByteArray DecoderMemory::serialized() const {
    QJsonObject failures;
    for (auto it = failures_.cbegin(); it != failures_.cend(); ++it) {
        failures.insert(it.key(), it.value());
    }
    QJsonObject strikes;
    for (auto it = strikes_.cbegin(); it != strikes_.cend(); ++it) {
        strikes.insert(it.key(), it.value());
    }
    QJsonObject root{{u"format"_s, kFormat},
                     {u"app"_s, appVersion_},
                     {u"failures"_s, failures},
                     {u"strikes"_s, strikes}};
    if (!attempt_.isEmpty()) {
        root.insert(u"attempt"_s, attempt_);
    }
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

void DecoderMemory::save() {
    if (persist_) {
        persist_(serialized());
    }
}

}  // namespace halo::mpv
