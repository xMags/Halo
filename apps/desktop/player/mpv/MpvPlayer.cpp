#include "mpv/MpvPlayer.h"
#include "mpv/PlaybackEnd.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QMetaObject>
#include <QStandardPaths>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace halo::mpv {

namespace {

// Options fixed before the instance starts. mpv is a video surface here: the
// app draws every control itself, so mpv's own OSD, key bindings and console
// are off.
constexpr auto kStartupOptions = std::to_array<MpvHandle::Option>({
    // The render API: the video item asks for every frame and says which
    // colour space to draw for.
    {"vo", "libmpv"},
    // Preserve fine detail when fitting a larger video to the display.
    {"dscale", "lanczos"},
    {"keep-open", "yes"},
    // What has played stays cached for seeking back: mpv's default 50 MiB
    // is about 20 seconds of a 4K stream, so a few presses of the back key
    // went past it and fetched the stream again. 150 MiB keeps about a
    // minute of 4K.
    {"demuxer-max-back-bytes", "150MiB"},
    // `keep-open` pauses at the end of a file, and mpv keeps `pause` from one
    // file to the next: every file starts playing, whatever the last one
    // was left at. Reset as the next file starts, so the one being replaced
    // never plays on for a moment first.
    {"reset-on-next-file", "pause"},
    {"idle", "yes"},
    // The app resolves streams itself; mpv's bundled scripts (youtube-dl
    // hook, on-screen controller) are not wanted and add start-up work.
    {"load-scripts", "no"},
    {"ytdl", "no"},
    {"terminal", "no"},
    {"osd-level", "0"},
    {"input-default-bindings", "no"},
    {"input-vo-keyboard", "no"},
    {"audio-client-name", "Halo"},
});

// Observation ids double as the property table below.
enum ObservedProperty : std::uint64_t {
    TimePos = 1,
    Duration,
    Pause,
    PausedForCache,
    Volume,
    Mute,
    Speed,
    HwdecCurrent,
    EofReached,
    CacheTime,
    VideoWidth,
    VideoHeight,
    VideoGamma,
    VideoMatrix,
    ChapterList,
};

/// How often a hardware decoder is checked on (`DecoderWatch`).
constexpr std::chrono::milliseconds kDecoderCheckInterval{500};

/// Playing this long on a hardware decoder clears its codec of earlier
/// unexplained ends (`DecoderMemory::attemptSucceeded`).
constexpr double kTrustedHardwareSeconds = 10.0;

/// The codecs mpv decodes in hardware when its own list is "all", which a
/// remembered failure cannot be taken out of: mpv's default list.
constexpr auto kDefaultHardwareCodecs = "h264,vc1,hevc,vp8,vp9,av1,prores,ffv1";

qint64 nowMs() {
    return QDateTime::currentMSecsSinceEpoch();
}

/// The `on_preloaded` hook's reply id.
constexpr std::uint64_t kPreloadedHook = 1;

/// Whether `hwdec-current` names a hardware decoder: empty while no video
/// decoder runs, `no` for software.
bool isHardwareDecoder(const QString& hwdec) {
    return !hwdec.isEmpty() && hwdec != QStringLiteral("no");
}

/// A number property read as text; none when mpv has no value for it.
std::optional<double> toNumber(const QString& text) {
    bool ok = false;
    const double value = text.toDouble(&ok);
    return ok ? std::optional<double>(value) : std::nullopt;
}

/// The bundled subtitle fonts: beside the executable in a packaged build, the
/// repository's folder in a development build. Empty when neither exists;
/// mpv then uses the system's fonts.
QByteArray subtitleFontsDir() {
    const QDir packaged(QCoreApplication::applicationDirPath() + QStringLiteral("/fonts"));
    if (packaged.exists()) {
        return QDir::toNativeSeparators(packaged.absolutePath()).toUtf8();
    }
#if defined(HALO_DEV_FONTS_DIR)
    const QDir development(QStringLiteral(HALO_DEV_FONTS_DIR));
    if (development.exists()) {
        return QDir::toNativeSeparators(development.absolutePath()).toUtf8();
    }
#endif
    return {};
}

}  // namespace

MpvPlayer::MpvPlayer(std::function<bool()> hardwareDecoding, QObject* parent)
    : MpvPlayer(std::move(hardwareDecoding), nullptr, parent) {}

MpvPlayer::MpvPlayer(std::function<bool()> hardwareDecoding, DecoderMemory* memory,
                     QObject* parent)
    : QObject(parent), hardwareDecoding_(std::move(hardwareDecoding)), memory_(memory) {
    decoderTimer_.setInterval(kDecoderCheckInterval);
    connect(&decoderTimer_, &QTimer::timeout, this, &MpvPlayer::checkDecoder);
    const auto api = MpvApi::shared();
    if (!api) {
        errorText_ = MpvApi::loadError();
        return;
    }

    // The byte arrays below stay alive until `create` has copied the options.
    const QByteArray fontsDir = subtitleFontsDir();
    // Compiled shaders, kept between runs: the first frame of a new video
    // format otherwise compiles them inside the render call (about 100 ms
    // measured), which stalls the scene long enough for mpv to drop frames.
    const QString cacheRoot = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    const QByteArray shaderCache =
        cacheRoot.isEmpty()
            ? QByteArray()
            : QDir::toNativeSeparators(cacheRoot + QStringLiteral("/mpv-shaders")).toUtf8();
    const QByteArray logFile = qgetenv("HALO_MPV_LOG");

    std::vector<MpvHandle::Option> options(kStartupOptions.begin(), kStartupOptions.end());
    if (!fontsDir.isEmpty()) {
        options.emplace_back("sub-fonts-dir", fontsDir.constData());
    }
    if (!shaderCache.isEmpty() && QDir().mkpath(QString::fromUtf8(shaderCache))) {
        options.emplace_back("gpu-shader-cache", "yes");
        options.emplace_back("gpu-shader-cache-dir", shaderCache.constData());
    }
    // Diagnostics only: HALO_MPV_SOFTWARE_GL=1 lets mpv draw on a software
    // renderer, which it refuses by default; it is how a machine with no GPU
    // (a virtual machine, WSL) can still run the checks.
    if (qEnvironmentVariableIntValue("HALO_MPV_SOFTWARE_GL") != 0) {
        options.emplace_back("gpu-sw", "yes");
    }
    // Diagnostics only: HALO_MPV_LOG=<file> writes mpv's verbose log there.
    if (!logFile.isEmpty()) {
        options.emplace_back("log-file", logFile.constData());
        options.emplace_back("msg-level", "all=v");
    }

    handle_ = MpvHandle::create(api, options, errorText_);
    if (!handle_) {
        return;
    }

    mpv_handle* const raw = handle_->get();
    const MpvApi& lib = handle_->api();
    lib.observeProperty(raw, TimePos, "time-pos", MPV_FORMAT_DOUBLE);
    lib.observeProperty(raw, Duration, "duration", MPV_FORMAT_DOUBLE);
    lib.observeProperty(raw, Pause, "pause", MPV_FORMAT_FLAG);
    lib.observeProperty(raw, PausedForCache, "paused-for-cache", MPV_FORMAT_FLAG);
    lib.observeProperty(raw, Volume, "volume", MPV_FORMAT_DOUBLE);
    lib.observeProperty(raw, Mute, "mute", MPV_FORMAT_FLAG);
    lib.observeProperty(raw, Speed, "speed", MPV_FORMAT_DOUBLE);
    lib.observeProperty(raw, HwdecCurrent, "hwdec-current", MPV_FORMAT_STRING);
    // With `keep-open` mpv holds the last frame at the end instead of ending
    // the file, so the end is this flag turning on, not an end-file event
    // (which also comes for a file that is merely replaced or stopped).
    lib.observeProperty(raw, EofReached, "eof-reached", MPV_FORMAT_FLAG);
    lib.observeProperty(raw, CacheTime, "demuxer-cache-time", MPV_FORMAT_DOUBLE);
    // The decoded picture, which the quality badge describes.
    lib.observeProperty(raw, VideoWidth, "video-params/dw", MPV_FORMAT_DOUBLE);
    lib.observeProperty(raw, VideoHeight, "video-params/dh", MPV_FORMAT_DOUBLE);
    lib.observeProperty(raw, VideoGamma, "video-params/gamma", MPV_FORMAT_STRING);
    lib.observeProperty(raw, VideoMatrix, "video-params/colormatrix", MPV_FORMAT_STRING);
    // Only that it changed: the list is read with `propertyString` by whoever
    // shows it.
    lib.observeProperty(raw, ChapterList, "chapter-list", MPV_FORMAT_NONE);
    lib.setWakeupCallback(raw, &MpvPlayer::onWakeup, this);
    // After a file opens and before its decoders start: where a hardware
    // decoding attempt is marked (`beginDecoderAttempt`).
    if (lib.hookAdd(raw, kPreloadedHook, "on_preloaded", 0) < 0) {
        qWarning() << "Could not watch mpv's decoder start";
    }

    const QString codecs = propertyString("hwdec-codecs");
    hardwareCodecs_ = (codecs.isEmpty() || codecs == QStringLiteral("all")
                           ? QString::fromLatin1(kDefaultHardwareCodecs)
                           : codecs)
                          .split(u',', Qt::SkipEmptyParts);
}

MpvPlayer::~MpvPlayer() {
    if (handle_) {
        // libmpv serializes this against an in-flight callback, so once it
        // returns nothing can reach this object any more.
        handle_->api().setWakeupCallback(handle_->get(), nullptr, nullptr);
    }
}

void MpvPlayer::shutdown() {
    if (shuttingDown_) {
        return;
    }
    // Let mpv retire its video output while Qt can still service render
    // callbacks. Freeing a live render context forces the video track off.
    shuttingDown_ = true;
    decoderTimer_.stop();
    // A quit is a clean end; the events that would say so are not read now.
    endDecoderAttempt();
    if (commandAsync({QStringLiteral("quit")}) == 0) {
        qWarning() << "Could not request mpv shutdown";
        emit shutdownFinished();
    }
}

void MpvPlayer::onWakeup(void* context) {
    auto* const self = static_cast<MpvPlayer*>(context);
    // One queued drain at a time is enough: it empties the whole event queue.
    if (self->wakeupQueued_.exchange(true)) {
        return;
    }
    QMetaObject::invokeMethod(self, &MpvPlayer::drainEvents, Qt::QueuedConnection);
}

void MpvPlayer::drainEvents() {
    wakeupQueued_.store(false);
    if (!handle_) {
        return;
    }

    const MpvApi& lib = handle_->api();
    for (;;) {
        const mpv_event* const event = lib.waitEvent(handle_->get(), 0.0);
        if (event->event_id == MPV_EVENT_NONE) {
            return;
        }
        // mpv waits on a hook until it is let go, shutting down or not.
        if (event->event_id == MPV_EVENT_HOOK) {
            const auto* hook = static_cast<const mpv_event_hook*>(event->data);
            if (!shuttingDown_ && event->reply_userdata == kPreloadedHook) {
                beginDecoderAttempt();
            }
            lib.hookContinue(handle_->get(), hook->id);
            continue;
        }
        if (shuttingDown_) {
            // In particular, do not dispatch a late file-loaded or end-of-file
            // event that might resume playback or start the next episode.
            if (event->event_id == MPV_EVENT_SHUTDOWN) {
                emit shutdownFinished();
                return;
            }
            continue;
        }
        switch (event->event_id) {
        case MPV_EVENT_PROPERTY_CHANGE:
            applyProperty(*static_cast<const mpv_event_property*>(event->data));
            break;
        case MPV_EVENT_FILE_LOADED:
            stoppedShort_ = false;
            noteLoadedCodec();
            if (!playbackError_.isEmpty()) {
                playbackError_.clear();
                emit playbackErrorChanged();
            }
            emit fileLoaded();
            break;
        case MPV_EVENT_END_FILE: {
            // Only a file that failed says why; a stop, a replace or the end
            // of the file are not errors.
            const auto* end = static_cast<const mpv_event_end_file*>(event->data);
            // The process survived the file, however it ended.
            endDecoderAttempt();
            if (end != nullptr && end->reason == MPV_END_FILE_REASON_ERROR) {
                playbackError_ = QString::fromUtf8(lib.errorString(end->error));
                if (playbackError_.isEmpty()) {
                    playbackError_ = QStringLiteral("unknown error");
                }
                emit playbackErrorChanged();
            }
            emit fileEnded();
            break;
        }
        case MPV_EVENT_COMMAND_REPLY:
            if (seekCommand_ != 0 && event->reply_userdata == seekCommand_) {
                seekCommand_ = 0;
                if (event->error < 0) {
                    setSeekTarget(std::nullopt);
                } else {
                    seekQueued_ = true;
                }
            }
            emit commandFinished(event->reply_userdata, event->error);
            break;
        case MPV_EVENT_SEEK:
            setSeekPending(true);
            break;
        case MPV_EVENT_PLAYBACK_RESTART:
            // Playing again after opening or a seek: the picture is live.
            setSeekPending(false);
            // A restart after mpv took the last seek is that seek landing.
            if (seekQueued_) {
                seekQueued_ = false;
                seekLanded_ = true;
            }
            if (!firstFrameReady_) {
                firstFrameReady_ = true;
                emit firstFrameReadyChanged();
            }
            break;
        case MPV_EVENT_SHUTDOWN:
            return;
        default:
            break;
        }
    }
}

void MpvPlayer::applyProperty(const mpv_event_property& property) {
    const bool hasValue = property.format != MPV_FORMAT_NONE && property.data != nullptr;

    // Assigns and signals only on change, so QML bindings are not re-run by
    // mpv's repeated identical updates.
    const auto assign = [this](auto& field, const auto& value, void (MpvPlayer::*signal)()) {
        if (field == value) {
            return;
        }
        field = value;
        (this->*signal)();
    };
    const auto number = [&](double fallback) {
        return hasValue ? *static_cast<const double*>(property.data) : fallback;
    };
    const auto flag = [&] {
        return hasValue && *static_cast<const int*>(property.data) != 0;
    };
    const auto text = [&] {
        return hasValue ? QString::fromUtf8(*static_cast<char* const*>(property.data)) : QString();
    };

    if (std::strcmp(property.name, "chapter-list") == 0) {
        emit chaptersChanged();
        return;
    }
    if (std::strcmp(property.name, "time-pos") == 0) {
        const double before = intendedPosition();
        assign(position_, number(0.0), &MpvPlayer::positionChanged);
        // The first position after the seek landed is where it went.
        if (seekLanded_) {
            seekLanded_ = false;
            seekTarget_.reset();
        }
        if (intendedPosition() != before) {
            emit intendedPositionChanged();
        }
        if (resumeTarget_.has_value() && resumeConfirmed(position_, *resumeTarget_)) {
            resumeTarget_.reset();
        }
    } else if (std::strcmp(property.name, "duration") == 0) {
        assign(duration_, number(0.0), &MpvPlayer::durationChanged);
    } else if (std::strcmp(property.name, "demuxer-cache-time") == 0) {
        assign(bufferedTo_, number(0.0), &MpvPlayer::bufferedToChanged);
    } else if (std::strcmp(property.name, "pause") == 0) {
        assign(paused_, flag(), &MpvPlayer::pausedChanged);
    } else if (std::strcmp(property.name, "paused-for-cache") == 0) {
        assign(buffering_, flag(), &MpvPlayer::bufferingChanged);
    } else if (std::strcmp(property.name, "volume") == 0) {
        assign(volume_, number(100.0), &MpvPlayer::volumeChanged);
    } else if (std::strcmp(property.name, "mute") == 0) {
        assign(muted_, flag(), &MpvPlayer::mutedChanged);
    } else if (std::strcmp(property.name, "speed") == 0) {
        assign(speed_, number(1.0), &MpvPlayer::speedChanged);
    } else if (std::strcmp(property.name, "eof-reached") == 0) {
        if (!flag()) {
            // Moved back from the end it was held at: it plays on.
            if (std::exchange(atEnd_, false)) {
                emit endLeft();
            }
            // Playing again (a seek back reconnects the stream): the cut it
            // was stopped at is over, so its message goes.
            if (std::exchange(stoppedShort_, false) && !playbackError_.isEmpty()) {
                playbackError_.clear();
                emit playbackErrorChanged();
            }
            return;
        }
        switch (fileEnd(position_, duration_, resumeTarget_.has_value())) {
        case FileEnd::PlayedOut:
            atEnd_ = true;
            emit endReached();
            return;
        case FileEnd::PastTheEnd:
            resumeTarget_.reset();
            seekAbsolute(0.0);
            // `keep-open` paused it at the end.
            setPaused(false);
            return;
        case FileEnd::StoppedShort:
            break;
        }
        // The source stopped sending before the end: the picture holds where
        // it stopped, and the viewer is told so rather than moved on.
        stoppedShort_ = true;
        playbackError_ = tr("The source stopped sending the video before its end.");
        emit playbackErrorChanged();
    } else if (std::strcmp(property.name, "hwdec-current") == 0) {
        noteDecoder(text());
        assign(hwdec_, text(), &MpvPlayer::hwdecChanged);
    } else if (std::strcmp(property.name, "video-params/dw") == 0) {
        assign(videoWidth_, static_cast<int>(number(0.0)), &MpvPlayer::videoFormatChanged);
    } else if (std::strcmp(property.name, "video-params/dh") == 0) {
        assign(videoHeight_, static_cast<int>(number(0.0)), &MpvPlayer::videoFormatChanged);
    } else if (std::strcmp(property.name, "video-params/gamma") == 0) {
        assign(videoGamma_, text(), &MpvPlayer::videoFormatChanged);
    } else if (std::strcmp(property.name, "video-params/colormatrix") == 0) {
        // This libmpv reports Dolby Vision as a colour matrix; it has no
        // dolby-vision-profile field to read.
        assign(dolbyVision_, text() == QStringLiteral("dolbyvision"), &MpvPlayer::videoFormatChanged);
    }
}

QString MpvPlayer::propertyString(const QByteArray& name) const {
    if (!handle_) {
        return {};
    }
    const MpvApi& lib = handle_->api();
    char* const value = lib.getPropertyString(handle_->get(), name.constData());
    if (value == nullptr) {
        return {};
    }
    const QString text = QString::fromUtf8(value);
    lib.free(value);
    return text;
}

bool MpvPlayer::setPropertyString(const QByteArray& name, const QByteArray& value) {
    if (!handle_) {
        return false;
    }
    return handle_->api().setPropertyString(handle_->get(), name.constData(), value.constData()) >=
           0;
}

quint64 MpvPlayer::commandAsync(const QStringList& arguments) {
    if (!handle_ || arguments.isEmpty()) {
        return 0;
    }
    std::vector<QByteArray> storage;
    storage.reserve(static_cast<std::size_t>(arguments.size()));
    for (const QString& argument : arguments) {
        storage.push_back(argument.toUtf8());
    }
    std::vector<const char*> argv;
    argv.reserve(storage.size() + 1);
    for (const QByteArray& argument : storage) {
        argv.push_back(argument.constData());
    }
    argv.push_back(nullptr);

    // mpv copies the arguments before this returns.
    const quint64 id = nextCommandId_++;
    const int status = handle_->api().commandAsync(handle_->get(), id, argv.data());
    return status >= 0 ? id : 0;
}

void MpvPlayer::loadFile(const QString& target, const QStringList& headerLines) {
    if (shuttingDown_) {
        return;
    }
    // Replaced for every file: the mpv handle is shared. Each line is appended
    // as one item, which takes the value as it is (setting the whole list would
    // split a value at its commas). The commands run in order.
    stoppedShort_ = false;
    atEnd_ = false;
    resumeTarget_.reset();
    forgetSeek();
    if (!playbackError_.isEmpty()) {
        playbackError_.clear();
        emit playbackErrorChanged();
    }
    // A new file has shown nothing yet.
    if (firstFrameReady_) {
        firstFrameReady_ = false;
        emit firstFrameReadyChanged();
    }
    setSeekPending(false);
    // Changing hwdec reinitializes an active decoder. Apply the choice only
    // at the next open, before loadfile can select a decoder.
    // Codecs whose hardware decoder failed on this machine start in software;
    // when every codec did, so does every file.
    const QStringList blocked = memory_ != nullptr ? memory_->blockedCodecs(nowMs()) : QStringList();
    const bool hardware =
        hardwareDecoding_() && !blocked.contains(QLatin1StringView(DecoderMemory::kAnyCodec));
    const QByteArray decoder = hardware ? QByteArrayLiteral("auto-safe") : QByteArrayLiteral("no");
    hardwareAllowed_ = hardware;
    fellBack_ = false;
    decoderWatch_.reset();
    decoderTimer_.stop();
    if (!setPropertyString("hwdec", decoder)) {
        playbackError_ = tr("Could not apply the hardware decoding setting.");
        emit playbackErrorChanged();
        return;
    }
    if (hardware) {
        QStringList allowed = hardwareCodecs_;
        allowed.removeIf([&blocked](const QString& codec) { return blocked.contains(codec); });
        // An empty list would mean mpv's default; a lone unknown name allows nothing.
        const QByteArray list = allowed.isEmpty() ? QByteArrayLiteral("none")
                                                  : allowed.join(u',').toUtf8();
        if (!setPropertyString("hwdec-codecs", list)) {
            qWarning().noquote() << "mpv refused hwdec-codecs" << list;
        }
        allowedCodecs_ = allowed;
    } else {
        allowedCodecs_.clear();
    }
    static_cast<void>(setPropertyString("http-header-fields", ""));
    for (const QString& line : headerLines) {
        static_cast<void>(
            commandAsync({QStringLiteral("change-list"), QStringLiteral("http-header-fields"),
                          QStringLiteral("append"), line}));
    }
    static_cast<void>(
        commandAsync({QStringLiteral("loadfile"), target, QStringLiteral("replace")}));
    if (hardware) {
        decoderClock_.start();
        decoderTimer_.start();
    }
}

void MpvPlayer::checkDecoder() {
    DecoderSample sample;
    sample.seconds = static_cast<double>(decoderClock_.elapsed()) / 1000.0;
    sample.hardware = isHardwareDecoder(hwdec_);
    sample.firstFrame = firstFrameReady_;
    sample.playing = !paused_ && !buffering_ && !seekPending_ && !atEnd_;
    sample.positionSeconds = position_;
    sample.bufferedSeconds = toNumber(propertyString("demuxer-cache-duration")).value_or(0.0);
    sample.avsyncSeconds = toNumber(propertyString("avsync"));
    if (decoderWatch_.shouldFallBack(sample)) {
        fallBackToSoftware();
        return;
    }
    // A file showing pictures from software decoding (its decoder could not
    // start on the card, which costs nothing) has no hardware to guard.
    if (attemptOpen_ && sample.firstFrame && !sample.hardware) {
        endDecoderAttempt();
        return;
    }
    // Time actually played on the hardware decoder, which a seek or a resume
    // jump does not add to.
    if (attemptOpen_ && sample.hardware && sample.firstFrame && sample.playing) {
        hardwareSeconds_ += std::chrono::duration<double>(kDecoderCheckInterval).count();
        if (hardwareSeconds_ >= kTrustedHardwareSeconds) {
            attemptOpen_ = false;
            memory_->attemptSucceeded();
        }
    }
}

QString MpvPlayer::videoCodec() const {
    return propertyString("current-tracks/video/codec");
}

QStringList MpvPlayer::videoTrackCodecs() const {
    QStringList codecs;
    const int count = propertyString("track-list/count").toInt();
    for (int index = 0; index < count; ++index) {
        const QByteArray track = "track-list/" + QByteArray::number(index);
        if (propertyString(track + "/type") != QStringLiteral("video")) {
            continue;
        }
        const QString codec = propertyString(track + "/codec");
        if (!codecs.contains(codec)) {
            codecs.append(codec);
        }
    }
    return codecs;
}

void MpvPlayer::beginDecoderAttempt() {
    if (memory_ == nullptr || !hardwareAllowed_) {
        return;
    }
    // Only codecs mpv may decode in hardware here can start a hardware
    // decoder: cover art and blocked codecs decode in software.
    QStringList candidates = videoTrackCodecs();
    candidates.removeIf([this](const QString& codec) { return !allowedCodecs_.contains(codec); });
    if (candidates.isEmpty()) {
        return;
    }
    // Tracks are chosen after this hook: with several candidates, which one
    // plays is not known yet, and an attempt that ends here counts for all.
    memory_->beginAttempt(candidates.size() == 1 ? candidates.front() : QString());
    attemptOpen_ = true;
    hardwareSeconds_ = 0.0;
}

void MpvPlayer::noteLoadedCodec() {
    if (!attemptOpen_) {
        return;
    }
    const QString codec = videoCodec();
    if (!allowedCodecs_.contains(codec)) {
        endDecoderAttempt();
        return;
    }
    memory_->noteAttemptCodec(codec);
}

void MpvPlayer::endDecoderAttempt() {
    if (!std::exchange(attemptOpen_, false)) {
        return;
    }
    memory_->endAttempt();
}

bool MpvPlayer::hardwareDecoding() const {
    return isHardwareDecoder(hwdec_);
}

void MpvPlayer::useSoftwareDecoding() {
    if (!hardwareDecoding() || shuttingDown_) {
        return;
    }
    qWarning().noquote() << "Software decoding chosen over hardware decoder" << hwdec_;
    fallBackToSoftware();
}

void MpvPlayer::fallBackToSoftware() {
    decoderTimer_.stop();
    qWarning().noquote() << "Hardware decoder" << hwdec_
                         << "failed; switching this file to software decoding";
    // Set mid-file, hwdec reinitializes the video decoder where it plays: the
    // file is not reopened, so its place, tracks and stream stay as they are.
    const QString codec = videoCodec();
    if (!setPropertyString("hwdec", "no")) {
        qWarning() << "Could not switch to software decoding";
        return;
    }
    if (memory_ != nullptr) {
        attemptOpen_ = false;
        memory_->recordFailure(codec, nowMs());
    }
    if (!std::exchange(fellBack_, true)) {
        emit fellBackToSoftware();
    }
}

void MpvPlayer::noteDecoder(const QString& next) {
    // mpv's own fallback: a hardware decoder that failed on frames leaves
    // software decoding in its place. Only within a file that has shown a
    // picture: as a file closes or opens, the decoder goes and comes back.
    if (!firstFrameReady_ || fellBack_ || !isHardwareDecoder(hwdec_) ||
        next != QStringLiteral("no")) {
        return;
    }
    decoderTimer_.stop();
    qWarning().noquote() << "mpv left hardware decoder" << hwdec_ << "for software decoding";
    if (memory_ != nullptr) {
        attemptOpen_ = false;
        memory_->recordFailure(videoCodec(), nowMs());
    }
    fellBack_ = true;
    emit fellBackToSoftware();
}

void MpvPlayer::setSeekPending(bool pending) {
    if (seekPending_ == pending) {
        return;
    }
    seekPending_ = pending;
    emit seekPendingChanged();
}

void MpvPlayer::stop() {
    decoderTimer_.stop();
    resumeTarget_.reset();
    atEnd_ = false;
    forgetSeek();
    // What went wrong with this file says nothing about the next one.
    stoppedShort_ = false;
    if (!playbackError_.isEmpty()) {
        playbackError_.clear();
        emit playbackErrorChanged();
    }
    static_cast<void>(commandAsync({QStringLiteral("stop")}));
}

double MpvPlayer::intendedPosition() const noexcept {
    return seekTarget_.value_or(position_);
}

void MpvPlayer::setSeekTarget(std::optional<double> target) {
    const double before = intendedPosition();
    seekTarget_ = target;
    if (intendedPosition() != before) {
        emit intendedPositionChanged();
    }
}

void MpvPlayer::forgetSeek() {
    setSeekTarget(std::nullopt);
    seekCommand_ = 0;
    seekQueued_ = false;
    seekLanded_ = false;
}

void MpvPlayer::seekTo(double target, const QStringList& command) {
    const double end = duration_ > 0.0 ? duration_ : std::numeric_limits<double>::max();
    const quint64 id = commandAsync(command);
    if (id == 0) {
        return;
    }
    setSeekTarget(std::clamp(target, 0.0, end));
    seekCommand_ = id;
    seekQueued_ = false;
    seekLanded_ = false;
}

void MpvPlayer::togglePause() {
    setPaused(!paused_);
}

void MpvPlayer::seekRelative(double seconds) {
    resumeTarget_.reset();
    // mpv adds a relative seek to one it has not carried out yet, so the
    // point is counted from the last seek's, not from where it plays.
    seekTo(intendedPosition() + seconds,
           {QStringLiteral("seek"), QString::number(seconds, 'f', 3), QStringLiteral("relative")});
}

void MpvPlayer::seekAbsolute(double seconds) {
    resumeTarget_.reset();
    seekTo(seconds,
           {QStringLiteral("seek"), QString::number(seconds, 'f', 3), QStringLiteral("absolute")});
}

void MpvPlayer::resumeFrom(double seconds) {
    seekAbsolute(seconds);
    resumeTarget_ = seconds;
}

void MpvPlayer::setPaused(bool paused) {
    static_cast<void>(setPropertyString("pause", paused ? "yes" : "no"));
}

std::optional<MpvPlayer::OutputLevel> MpvPlayer::outputLevel() const {
    bool known = false;
    const double percent = propertyString("ao-volume").toDouble(&known);
    if (!known) {
        return std::nullopt;
    }
    return OutputLevel{percent, propertyString("ao-mute") == QStringLiteral("yes"),
                       propertyString("current-ao")};
}

bool MpvPlayer::setOutputLevel(double percent, bool unmute) {
    if (!setPropertyString("ao-volume",
                           QByteArray::number(qBound(0.0, percent, 100.0), 'f', 3))) {
        return false;
    }
    if (unmute) {
        static_cast<void>(setPropertyString("ao-mute", "no"));
    }
    return true;
}

void MpvPlayer::setVolume(double percent) {
    static_cast<void>(
        setPropertyString("volume", QByteArray::number(qBound(0.0, percent, 130.0), 'f', 1)));
}

void MpvPlayer::setMuted(bool muted) {
    static_cast<void>(setPropertyString("mute", muted ? "yes" : "no"));
}

void MpvPlayer::setFill(bool fill) {
    if (fill_ == fill) {
        return;
    }
    fill_ = fill;
    // Remembered even before a player exists, so the choice is applied when it does.
    static_cast<void>(setPropertyString("panscan", fill ? "1.0" : "0.0"));
    emit fillChanged();
}

void MpvPlayer::setSpeed(double factor) {
    static_cast<void>(
        setPropertyString("speed", QByteArray::number(qBound(0.25, factor, 4.0), 'f', 2)));
}

}  // namespace halo::mpv
