#include "models/PlaybackSession.h"

#include "api/Bounded.h"
#include "browse/DetailFacts.h"
#include "browse/HomeRows.h"
#include "models/NoticeMap.h"
#include "net/CrossHostRequest.h"
#include "rules/PlayableSource.h"
#include "rules/PlayerRules.h"
#include "rules/RequestHeaders.h"
#include "rules/StatusVideo.h"

#include <QDateTime>
#include <QJsonObject>

namespace halo::app {

namespace {
using Qt::Literals::StringLiterals::operator""_s;

/// How long the probe for a status clip may take before the link is just played.
constexpr int kStatusProbeMilliseconds = 8000;
}  // namespace

PlaybackSession::PlaybackSession(AppData& data, mpv::MpvPlayer& player, SavedRoots savedRoots,
                                 ResumesSaved resumesSaved, QObject* parent)
    : QObject(parent),
      data_(data),
      player_(player),
      savedRoots_(std::move(savedRoots)),
      resumesSaved_(std::move(resumesSaved)),
      gate_(data, [this] {
          return PlaybackGate::Moment{resting(), player_.intendedPosition()};
      }) {
    connect(&gate_, &PlaybackGate::takenOver, this, &PlaybackSession::onTakenOver);
    connect(&player_, &mpv::MpvPlayer::pausedChanged, &gate_, &PlaybackGate::report);
    stageTimer_.setInterval(kStageMilliseconds);
    reportTimer_.setInterval(kReportMilliseconds);
    connect(&stageTimer_, &QTimer::timeout, this, [this] { stage(false); });
    connect(&reportTimer_, &QTimer::timeout, this, [this] { data_.reportWatchStates({}); });
    lengthWait_.setSingleShot(true);
    lengthWait_.setInterval(kLengthWaitMilliseconds);
    connect(&lengthWait_, &QTimer::timeout, this, [this] {
        lengthWaitOver_ = true;
        resumeOnce();
    });
    // Nothing plays on behind the sign-in page, and nothing more is staged
    // for an account that is going away.
    connect(&data_, &AppData::accountEnding, this, [this] { stop(); });
    connect(&player_, &mpv::MpvPlayer::fileLoaded, this, [this] {
        fileIn_ = true;
        if (active_) {
            lengthWait_.start();
        }
        resumeOnce();
    });
    // The length can be learned after the file is in.
    connect(&player_, &mpv::MpvPlayer::durationChanged, this, &PlaybackSession::resumeOnce);
    connect(&player_, &mpv::MpvPlayer::endReached, this, [this] {
        if (active_) {
            stage(true);
            data_.reportWatchStates({});
        }
    });
}

bool PlaybackSession::resting() const {
    return player_.paused() || !notReady_.isEmpty() || !refusal_.isEmpty() ||
           !player_.playbackError().isEmpty();
}

// Picks up where the viewer left off, once: when the file is in and its
// length is known, or a little later without it (a stream that never says).
void PlaybackSession::resumeOnce() {
    if (!active_ || seeked_ || !fileIn_) {
        return;
    }
    switch (core::resumeStep(resumeAt_, player_.duration(), player_.position(), lengthWaitOver_)) {
    case core::ResumeStep::Wait:
        return;
    case core::ResumeStep::Seek:
        player_.resumeFrom(resumeAt_);
        break;
    case core::ResumeStep::Skip:
        break;
    }
    seeked_ = true;
    lengthWait_.stop();
}

void PlaybackSession::retry() {
    if (source_.isEmpty()) {
        return;
    }
    // Copies: `start` stops first, which clears what it was given.
    const QVariantMap subject = subject_;
    const QVariantMap source = source_;
    start(subject, source);
}

void PlaybackSession::takeOver(const QString& screenId) {
    if (refusal_.isEmpty() || source_.isEmpty()) {
        return;
    }
    StartOptions options;
    options.takeOver = screenId;
    if (resumeAt_ > 0.0) {
        options.resumeAt = resumeAt_;
    }
    // Copies: starting stops first, which clears what it was given.
    const QVariantMap subject = subject_;
    const QVariantMap source = source_;
    startWith(subject, source, options);
}

void PlaybackSession::refuse(const core::PlaybackNotice& notice) {
    refusal_ = noticeMap(notice);
    notReady_.clear();
    stageTimer_.stop();
    reportTimer_.stop();
    lengthWait_.stop();
    emit changed();
}

void PlaybackSession::onTakenOver(const core::PlaybackNotice& notice) {
    if (!active_) {
        return;
    }
    // Kept for `takeOver`, and saved for wherever it is watched next.
    resumeAt_ = player_.intendedPosition();
    stage(false);
    data_.reportWatchStates({});
    dropProbe();
    player_.stop();
    refuse(notice);
}

void PlaybackSession::start(const QVariantMap& subject, const QVariantMap& source) {
    startWith(subject, source, {});
}

void PlaybackSession::startWith(const QVariantMap& subject, const QVariantMap& source,
                                const StartOptions& options) {
    if (active_) {
        stop();
    }
    const QString url = source.value(u"url"_s).toString();
    if (url.isEmpty()) {
        return;
    }
    subject_ = subject;
    source_ = source;
    const QStringList roots = savedRoots_ ? savedRoots_() : QStringList();
    const core::PlayableSource kind = core::classifyPlayableSource(url, roots);
    // A subtitle saved with a download is only ever a file beside it.
    localSubtitle_ = source.value(u"subtitle"_s).toString();
    if (!localSubtitle_.isEmpty() &&
        core::classifyPlayableSource(localSubtitle_, roots) != core::PlayableSource::Saved) {
        localSubtitle_.clear();
    }
    itemId_ = subject.value(u"itemId"_s).toString();
    videoId_ = subject.value(u"videoId"_s).toString();
    name_ = subject.value(u"showName"_s).toString();
    if (name_.isEmpty()) {
        name_ = subject.value(u"title"_s).toString();
    }
    poster_ = subject.contains(u"poster"_s) ? std::optional(subject.value(u"poster"_s).toString())
                                            : std::nullopt;
    title_ = subject.value(u"title"_s).toString();
    subtitle_ = core::episodeLabel(subject.value(u"episodeLabel"_s).toString());
    resumeAt_ = 0.0;
    const bool resumes = !resumesSaved_ || resumesSaved_();
    if (const auto saved = data_.watchStates.forVideo(videoId_);
        resumes && saved.has_value() && !core::isFinishedWatchState(*saved)) {
        resumeAt_ = saved->positionSec;
    }
    resumeAt_ = options.resumeAt.value_or(resumeAt_);
    seeked_ = false;
    fileIn_ = false;
    lengthWaitOver_ = false;
    lengthWait_.stop();
    active_ = true;
    // What the add-on says this stream needs; a saved file has no stream.
    const QJsonObject stream = QJsonObject::fromVariantMap(source.value(u"stream"_s).toMap());
    const QJsonObject headers = stream.value(u"behaviorHints"_s)
                                    .toObject()
                                    .value(u"proxyHeaders"_s)
                                    .toObject()
                                    .value(u"request"_s)
                                    .toObject();
    const QStringList lines = core::headerLines(headers);
    const QString filename = source.value(u"filename"_s).toString();
    // The size the add-on declared for the file, which tells a short title
    // from a debrid status clip of the same length.
    std::optional<qint64> declaredBytes;
    if (const QJsonValue size = stream.value(u"behaviorHints"_s).toObject().value(u"videoSize"_s);
        size.isDouble() && size.toDouble() > 0) {
        declaredBytes = core::boundedCast<qint64>(size.toDouble());
    }
    notReady_.clear();
    refusal_.clear();
    ++startGeneration_;
    if (kind == core::PlayableSource::Refused) {
        notReady_ = {{u"title"_s, tr("This source cannot be played")},
                     {u"text"_s, tr("Its address is not a web link or a saved file. Choose "
                                    "another source.")},
                     {u"canRetry"_s, false}};
        emit changed();
        return;
    }
    stageTimer_.start();
    reportTimer_.start();
    emit changed();
    if (kind != core::PlayableSource::Web) {
        open(url, lines, filename);
        return;
    }
    // Asked first: the look at the link below already opens it, and opening
    // one of the server's own is what counts as a play.
    gate_.enter(url, options.takeOver,
                [this, stream = Stream{url, lines, filename, declaredBytes}](
                    const std::optional<core::PlaybackNotice>& notice) {
                    if (notice.has_value()) {
                        refuse(*notice);
                        return;
                    }
                    openUnlessNotReady(stream);
                });
}

void PlaybackSession::openUnlessNotReady(const Stream& stream) {
    const std::shared_ptr<core::HttpTransport> transport = data_.session().transport();
    if (!transport) {
        open(stream.url, stream.headerLines, stream.filename);
        return;
    }
    // A debrid add-on that has no file ready answers with a short clip that
    // says so; ask first, so the clip is not played as if it were the title.
    // A pasted link (no identity) may really be a short clip, so only the
    // known links count there. Fails open: any trouble just plays the link.
    const bool bySize = !itemId_.isEmpty();
    core::HttpRequest request;
    request.method = "GET";
    request.url = QUrl(stream.url);
    request.headers = core::headersFromLines(stream.headerLines);
    request.headers.append({QByteArrayLiteral("Range"), QByteArrayLiteral("bytes=0-0")});
    request.headersOnly = true;
    request.timeoutMilliseconds = kStatusProbeMilliseconds;
    const quint64 generation = startGeneration_;
    const auto onAnswer = [this, generation, stream,
                           bySize](core::Result<core::HttpResponse> answer) {
        if (generation != startGeneration_ || !active_) {
            return;
        }
        probe_.reset();
        if (answer.has_value() && (answer->status == 200 || answer->status == 206)) {
            core::PlaybackAnswer seen;
            seen.url = answer->finalUrl.isEmpty() ? stream.url : answer->finalUrl.toString();
            if (const QByteArray type = answer->header("content-type"); !type.isEmpty()) {
                seen.contentType = QString::fromLatin1(type);
            }
            seen.totalBytes = core::totalBytesOf(
                answer->status, QString::fromLatin1(answer->header("content-range")),
                QString::fromLatin1(answer->header("content-length")));
            if (const auto kind = core::statusVideoKind(seen, bySize, stream.declaredBytes)) {
                const core::StatusVideoCopy copy = core::statusVideoCopy(*kind);
                // A failed download stays failed; the others may change.
                notReady_ = {{u"title"_s, copy.title},
                             {u"text"_s, copy.text},
                             {u"canRetry"_s, *kind != core::StatusVideoKind::Failed}};
                emit changed();
                return;
            }
        }
        open(stream.url, stream.headerLines, stream.filename);
    };
    // The clip, like the file, is often on another host than the link.
    probe_ = core::sendAcrossHosts(transport, std::move(request), onAnswer);
}

void PlaybackSession::dropProbe() {
    ++startGeneration_;
    if (probe_) {
        probe_->cancel();
        probe_.reset();
    }
}

void PlaybackSession::open(const QString& url, const QStringList& headerLines,
                           const QString& filename) {
    player_.loadFile(url, headerLines);
    const QString type = subject_.value(u"type"_s).toString();
    emit opened(type, videoId_, url, filename, headerLines, itemId_, localSubtitle_);
    if (!itemId_.isEmpty() && !videoId_.isEmpty()) {
        emit started(type, videoId_, url, filename, headerLines, itemId_);
    }
}

core::WatchState PlaybackSession::snapshot(bool final) const {
    core::WatchState state;
    state.videoId = videoId_;
    state.itemId = itemId_;
    state.durationSec = player_.duration();
    // A finished playback is the whole of it, so it never resumes from the credits.
    // A seek still on its way counts: closing right after one keeps its point.
    state.positionSec = final ? player_.duration() : player_.intendedPosition();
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

void PlaybackSession::prepareToClose() {
    // Staged on this PC, which keeps it through the exit; it is sent at the
    // next report, at the latest when the app starts again.
    stage(false);
    gate_.leave();
}

void PlaybackSession::stop() {
    if (!active_) {
        return;
    }
    stage(false);
    active_ = false;
    dropProbe();
    gate_.leave();
    notReady_.clear();
    refusal_.clear();
    subject_.clear();
    source_.clear();
    stageTimer_.stop();
    reportTimer_.stop();
    lengthWait_.stop();
    data_.reportWatchStates({});
    player_.stop();
    emit changed();
}

}  // namespace halo::app
