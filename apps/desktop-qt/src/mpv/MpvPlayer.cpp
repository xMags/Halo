#include "mpv/MpvPlayer.h"

#include <QByteArray>
#include <QMetaObject>

#include <array>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

namespace halo::mpv {

namespace {

// Options fixed before the instance starts. libmpv is a video surface here:
// the app draws every control itself, so mpv's own OSD, key bindings and
// console are off.
constexpr std::array<MpvHandle::Option, 11> kStartupOptions{{
    // Without this mpv picks its own output (gpu-next) and opens a separate
    // window instead of drawing into the render context.
    {"vo", "libmpv"},
    // The app resolves streams itself; mpv's bundled Lua scripts (youtube-dl
    // hook, auto profiles) are not wanted and add start-up work.
    {"load-scripts", "no"},
    {"ytdl", "no"},
    {"terminal", "no"},
    {"osd-level", "0"},
    {"input-default-bindings", "no"},
    {"input-vo-keyboard", "no"},
    {"hwdec", "auto-safe"},
    {"keep-open", "yes"},
    {"idle", "yes"},
    {"audio-client-name", "Halo"},
}};

// Observation ids double as the property table below.
enum ObservedProperty : std::uint64_t {
    TimePos = 1,
    Duration,
    Pause,
    PausedForCache,
    Volume,
    HwdecCurrent,
};

}  // namespace

MpvPlayer::MpvPlayer(QObject* parent) : QObject(parent) {
    const auto api = MpvApi::shared();
    if (!api) {
        errorText_ = MpvApi::loadError();
        return;
    }

    std::vector<MpvHandle::Option> options(kStartupOptions.begin(), kStartupOptions.end());
    // Diagnostics only: HALO_MPV_LOG=<file> writes mpv's verbose log there.
    const QByteArray logFile = qgetenv("HALO_MPV_LOG");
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
    lib.observeProperty(raw, HwdecCurrent, "hwdec-current", MPV_FORMAT_STRING);
    lib.setWakeupCallback(raw, &MpvPlayer::onWakeup, this);
}

MpvPlayer::~MpvPlayer() {
    if (handle_) {
        // libmpv serializes this against an in-flight callback, so once it
        // returns nothing can reach this object any more.
        handle_->api().setWakeupCallback(handle_->get(), nullptr, nullptr);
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
        switch (event->event_id) {
        case MPV_EVENT_PROPERTY_CHANGE:
            applyProperty(*static_cast<const mpv_event_property*>(event->data));
            break;
        case MPV_EVENT_FILE_LOADED:
            emit fileLoaded();
            break;
        case MPV_EVENT_END_FILE:
            emit endReached();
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
    const auto assign = [this](auto& field, auto value, void (MpvPlayer::*signal)()) {
        if (field == value) {
            return;
        }
        field = value;
        (this->*signal)();
    };

    if (std::strcmp(property.name, "time-pos") == 0) {
        assign(position_, hasValue ? *static_cast<const double*>(property.data) : 0.0,
               &MpvPlayer::positionChanged);
    } else if (std::strcmp(property.name, "duration") == 0) {
        assign(duration_, hasValue ? *static_cast<const double*>(property.data) : 0.0,
               &MpvPlayer::durationChanged);
    } else if (std::strcmp(property.name, "pause") == 0) {
        assign(paused_, hasValue && *static_cast<const int*>(property.data) != 0,
               &MpvPlayer::pausedChanged);
    } else if (std::strcmp(property.name, "paused-for-cache") == 0) {
        assign(buffering_, hasValue && *static_cast<const int*>(property.data) != 0,
               &MpvPlayer::bufferingChanged);
    } else if (std::strcmp(property.name, "volume") == 0) {
        assign(volume_, hasValue ? *static_cast<const double*>(property.data) : 100.0,
               &MpvPlayer::volumeChanged);
    } else if (std::strcmp(property.name, "hwdec-current") == 0) {
        const QString value =
            hasValue ? QString::fromUtf8(*static_cast<char* const*>(property.data)) : QString();
        assign(hwdec_, value, &MpvPlayer::hwdecChanged);
    }
}

void MpvPlayer::runCommand(std::initializer_list<const char*> arguments) {
    if (!handle_) {
        return;
    }
    std::vector<const char*> argv(arguments);
    argv.push_back(nullptr);
    // Fire and forget: playback problems come back as events, and a failed
    // seek on a stream that cannot seek is not worth surfacing.
    static_cast<void>(handle_->api().command(handle_->get(), argv.data()));
}

void MpvPlayer::loadFile(const QString& target) {
    if (!renderReady_) {
        pendingTarget_ = target;
        return;
    }
    const QByteArray utf8 = target.toUtf8();
    runCommand({"loadfile", utf8.constData(), "replace"});
}

void MpvPlayer::onRenderContextReady() {
    renderReady_ = true;
    if (pendingTarget_.isEmpty()) {
        return;
    }
    const QString target = std::exchange(pendingTarget_, QString());
    loadFile(target);
}

void MpvPlayer::togglePause() {
    runCommand({"cycle", "pause"});
}

void MpvPlayer::seekRelative(double seconds) {
    const QByteArray amount = QByteArray::number(seconds, 'f', 3);
    runCommand({"seek", amount.constData(), "relative"});
}

void MpvPlayer::seekAbsolute(double seconds) {
    const QByteArray target = QByteArray::number(seconds, 'f', 3);
    runCommand({"seek", target.constData(), "absolute"});
}

void MpvPlayer::setVolume(double percent) {
    if (!handle_) {
        return;
    }
    const QByteArray value = QByteArray::number(qBound(0.0, percent, 130.0), 'f', 1);
    static_cast<void>(handle_->api().setPropertyString(handle_->get(), "volume", value.constData()));
}

}  // namespace halo::mpv
