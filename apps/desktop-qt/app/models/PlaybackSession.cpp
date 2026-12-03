#include "models/PlaybackSession.h"

#include "browse/HomeRows.h"
#include "rules/RequestHeaders.h"

#include <QDateTime>
#include <QJsonObject>

namespace halo::app {

namespace {
using Qt::Literals::StringLiterals::operator""_s;
}

PlaybackSession::PlaybackSession(AppData& data, mpv::MpvPlayer& player, QObject* parent)
    : QObject(parent), data_(data), player_(player) {
    stageTimer_.setInterval(kStageMilliseconds);
    reportTimer_.setInterval(kReportMilliseconds);
    connect(&stageTimer_, &QTimer::timeout, this, [this] { stage(false); });
    connect(&reportTimer_, &QTimer::timeout, this, [this] { data_.reportWatchStates({}); });
    connect(&player_, &mpv::MpvPlayer::fileLoaded, this, [this] {
        // Picks up where the viewer left off, once, when the file is in.
        // A saved position at or past the end (a different cut of the film)
        // is not resumed.
        const bool inside =
            player_.duration() <= 0.0 || resumeAt_ < player_.duration() - kResumeMinimumSeconds;
        if (active_ && !localSubtitle_.isEmpty()) {
            // The subtitle saved with this download, chosen when the video is in.
            static_cast<void>(
                player_.commandAsync({u"sub-add"_s, localSubtitle_, u"select"_s, u"Downloaded"_s}));
            localSubtitle_.clear();
        }
        if (active_ && !seeked_ && resumeAt_ > kResumeMinimumSeconds && inside) {
            seeked_ = true;
            player_.seekAbsolute(resumeAt_);
        }
    });
    connect(&player_, &mpv::MpvPlayer::endReached, this, [this] {
        if (active_) {
            stage(true);
            data_.reportWatchStates({});
        }
    });
}

void PlaybackSession::start(const QVariantMap& subject, const QVariantMap& source) {
    if (active_) {
        stop();
    }
    const QString url = source.value(u"url"_s).toString();
    if (url.isEmpty()) {
        return;
    }
    subject_ = subject;
    localSubtitle_ = source.value(u"subtitle"_s).toString();
    itemId_ = subject.value(u"itemId"_s).toString();
    videoId_ = subject.value(u"videoId"_s).toString();
    name_ = subject.value(u"showName"_s).toString();
    if (name_.isEmpty()) {
        name_ = subject.value(u"title"_s).toString();
    }
    poster_ = subject.contains(u"poster"_s) ? std::optional(subject.value(u"poster"_s).toString())
                                            : std::nullopt;
    title_ = subject.value(u"title"_s).toString();
    subtitle_ = subject.value(u"episodeLabel"_s).toString();
    resumeAt_ = 0.0;
    if (const auto saved = data_.watchStates.forVideo(videoId_);
        saved.has_value() && !core::isFinishedWatchState(*saved)) {
        resumeAt_ = saved->positionSec;
    }
    seeked_ = false;
    active_ = true;
    // What the add-on says this stream needs; a saved file has no stream.
    const QJsonObject stream = QJsonObject::fromVariantMap(source.value(u"stream"_s).toMap());
    const QJsonObject headers = stream.value(u"behaviorHints"_s)
                                    .toObject()
                                    .value(u"proxyHeaders"_s)
                                    .toObject()
                                    .value(u"request"_s)
                                    .toObject();
    player_.loadFile(url, core::headerLines(headers));
    stageTimer_.start();
    reportTimer_.start();
    emit changed();
    if (!itemId_.isEmpty() && !videoId_.isEmpty()) {
        emit started(subject.value(u"type"_s).toString(), videoId_, url,
                     source.value(u"filename"_s).toString());
    }
}

core::WatchState PlaybackSession::snapshot(bool final) const {
    core::WatchState state;
    state.videoId = videoId_;
    state.itemId = itemId_;
    state.durationSec = player_.duration();
    // A finished playback is the whole of it, so it never resumes from the credits.
    state.positionSec = final ? player_.duration() : player_.position();
    state.name = name_;
    state.poster = poster_;
    state.updatedAt = QDateTime::currentMSecsSinceEpoch();
    state.watched =
        final || (state.durationSec > 0 && state.positionSec / state.durationSec >= 0.95);
    return state;
}

void PlaybackSession::stage(bool final) {
    // Nothing to say before the file has a length: an unloaded player would
    // overwrite real progress with zeros. A video with no identity (a pasted
    // web link) is played away from the history.
    if (!active_ || videoId_.isEmpty() || itemId_.isEmpty() || player_.duration() <= 0.0) {
        return;
    }
    data_.outbox.stage({snapshot(final)});
}

void PlaybackSession::stop() {
    if (!active_) {
        return;
    }
    stage(false);
    active_ = false;
    subject_.clear();
    stageTimer_.stop();
    reportTimer_.stop();
    data_.reportWatchStates({});
    player_.stop();
    emit changed();
}

}  // namespace halo::app
