#include "api/PlaybackRules.h"

#include "api/Bounded.h"

#include <QJsonArray>

#include <algorithm>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

/// The most bars that still read as a count at a glance.
constexpr int kMaxSegments = 10;
/// Reports more often than this would be a mistake; rarer ones are useless.
constexpr int kMinReportSeconds = 5;
constexpr int kMaxReportSeconds = 600;

int smallCount(const QJsonValue& value) {
    return std::clamp(boundedCast<int>(value.toDouble()).value_or(0), 0, kMaxSegments);
}

std::optional<PlayMeter> readMeter(const QJsonValue& value) {
    const QJsonObject object = value.toObject();
    PlayMeter meter;
    meter.text = object.value(u"text"_s).toString();
    if (meter.text.isEmpty()) {
        return std::nullopt;
    }
    meter.detail = object.value(u"detail"_s).toString();
    meter.segments = smallCount(object.value(u"segments"_s));
    meter.remaining = std::min(smallCount(object.value(u"remaining"_s)), meter.segments);
    const QString tone = object.value(u"tone"_s).toString();
    meter.tone = tone == u"low"_s || tone == u"empty"_s ? tone : u"normal"_s;
    return meter;
}

QList<TakeOver> readTakeOvers(const QJsonValue& actions) {
    QList<TakeOver> takeOvers;
    for (const QJsonValue& value : actions.toArray()) {
        const QJsonObject action = value.toObject();
        const TakeOver takeOver{action.value(u"label"_s).toString(),
                                action.value(u"screenId"_s).toString()};
        if (action.value(u"kind"_s) == u"take_over"_s && !takeOver.label.isEmpty() &&
            !takeOver.screenId.isEmpty()) {
            takeOvers.append(takeOver);
        }
    }
    return takeOvers;
}

QString stateName(PlaybackState state) {
    switch (state) {
    case PlaybackState::Start:
        return u"start"_s;
    case PlaybackState::Playing:
        return u"playing"_s;
    case PlaybackState::Paused:
        return u"paused"_s;
    case PlaybackState::Stopped:
        return u"stopped"_s;
    }
    return u"stopped"_s;
}

}  // namespace

std::optional<PlaybackNotice> readPlaybackNotice(const QJsonValue& value) {
    const QJsonObject object = value.toObject();
    PlaybackNotice notice;
    notice.title = object.value(u"title"_s).toString();
    if (notice.title.isEmpty()) {
        return std::nullopt;
    }
    notice.kind = object.value(u"kind"_s).toString();
    notice.text = object.value(u"text"_s).toString();
    notice.label = object.value(u"label"_s).toString();
    if (notice.label.isEmpty()) {
        notice.label = notice.title;
    }
    notice.takeOvers = readTakeOvers(object.value(u"actions"_s));
    return notice;
}

Allowance readAllowance(const QJsonObject& answer) {
    Allowance allowance;
    allowance.meter = readMeter(answer.value(u"meter"_s));
    allowance.notice = readPlaybackNotice(answer.value(u"notice"_s));
    if (const QJsonValue at = answer.value(u"refreshAt"_s); at.isDouble()) {
        allowance.refreshAt = boundedCast<qint64>(at.toDouble());
    }
    return allowance;
}

PlaybackVerdict readPlaybackVerdict(const QJsonObject& answer) {
    PlaybackVerdict verdict;
    verdict.notice = readPlaybackNotice(answer.value(u"notice"_s));
    // Refused only with a reason to show: a card without words helps nobody.
    verdict.allowed = answer.value(u"allowed"_s) != false || !verdict.notice.has_value();
    if (const QJsonValue every = answer.value(u"reportEverySeconds"_s); every.isDouble()) {
        verdict.reportEverySeconds =
            std::clamp(boundedCast<int>(every.toDouble()).value_or(kMaxReportSeconds),
                       kMinReportSeconds, kMaxReportSeconds);
    }
    return verdict;
}

QJsonObject playbackReportBody(const PlaybackReport& report) {
    QJsonObject body{{u"link"_s, report.link}, {u"state"_s, stateName(report.state)}};
    if (!report.device.isEmpty()) {
        body.insert(u"device"_s, report.device);
    }
    if (!report.takeOver.isEmpty()) {
        body.insert(u"takeOver"_s, report.takeOver);
    }
    if (report.positionSec > 0.0) {
        body.insert(u"positionSec"_s, report.positionSec);
    }
    return body;
}

bool isServerPlayLink(const QString& url, const QString& playLinks) {
    return !playLinks.isEmpty() && url.startsWith(playLinks);
}

QString downloadLink(const QString& url, const QString& playLinks) {
    if (!isServerPlayLink(url, playLinks)) {
        return url;
    }
    return url + (url.contains(u'?') ? u'&' : u'?') + u"for=download"_s;
}

}  // namespace halo::core
