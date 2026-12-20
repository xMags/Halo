#include "diagnostics/PlaybackStats.h"

#include <QByteArray>
#include <QDateTime>
#include <QIODevice>

namespace halo::app {

namespace {

constexpr int kTickMs = 1000;

QString timeNow() {
    return QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
}

}  // namespace

PlaybackStats::PlaybackStats(mpv::MpvPlayer& player, const QString& path, QObject* parent)
    : QObject(parent), player_(player), file_(path) {
    if (!file_.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
        return;
    }
    writeLine(QStringLiteral("%1 log started").arg(timeNow()));
    ticks_.setInterval(kTickMs);
    ticks_.setTimerType(Qt::PreciseTimer);
    connect(&ticks_, &QTimer::timeout, this, &PlaybackStats::sample);
    connect(&player_, &mpv::MpvPlayer::fileLoaded, this, &PlaybackStats::begin);
    connect(&player_, &mpv::MpvPlayer::fileEnded, this, &PlaybackStats::end);
    connect(&player_, &mpv::MpvPlayer::firstFrameReadyChanged, this, &PlaybackStats::describe);
}

void PlaybackStats::begin() {
    // Only the scheme is read from the path: the URL itself carries keys.
    const QString path = player_.propertyString("path");
    stream_ = path.startsWith(u"http://") || path.startsWith(u"https://");
    writeLine(QStringLiteral("%1 opened a %2")
                  .arg(timeNow(), stream_ ? QStringLiteral("stream") : QStringLiteral("file")));
    last_ = counters();
    previewFrames_ = 0;
    sinceTick_.start();
    ticks_.start();
    describe();
}

void PlaybackStats::describe() {
    // The format is known only once the first frame is up.
    if (!ticks_.isActive() || !player_.firstFrameReady()) {
        return;
    }
    writeLine(QStringLiteral("%1 format: %2 %3x%4 %5 fps, gamma %6, hwdec %7, display %8 Hz, "
                             "video-sync %9")
                  .arg(timeNow(), player_.propertyString("video-codec"),
                       player_.propertyString("video-params/w"),
                       player_.propertyString("video-params/h"),
                       player_.propertyString("container-fps"),
                       player_.propertyString("video-params/gamma"),
                       player_.propertyString("hwdec-current"),
                       player_.propertyString("display-fps"),
                       player_.propertyString("video-sync")));
}

void PlaybackStats::sample() {
    const qint64 late = sinceTick_.restart() - kTickMs;
    const Counters now = counters();
    Counters before = last_.value_or(now);
    // mpv restarts its counters when the video output starts, which can be
    // after the file is reported loaded: a counter that went back starts
    // the count again from here.
    if (now.dropped < before.dropped || now.decoderDropped < before.decoderDropped ||
        now.delayed < before.delayed || now.mistimed < before.mistimed) {
        before = now;
    }
    last_ = now;
    const int previews = previewFrames_;
    previewFrames_ = 0;

    QString line =
        QStringLiteral("%1 pos %2 %3 | drop +%4 dec-drop +%5 late +%6 mistimed +%7 | "
                       "vsync-jitter %8 avsync %9 | preview %10 | gui-late %11 ms")
            .arg(timeNow())
            .arg(number("time-pos"), 0, 'f', 1)
            .arg(player_.paused() ? QStringLiteral("paused") : QStringLiteral("playing"))
            .arg(now.dropped - before.dropped)
            .arg(now.decoderDropped - before.decoderDropped)
            .arg(now.delayed - before.delayed)
            .arg(now.mistimed - before.mistimed)
            .arg(number("vsync-jitter"), 0, 'f', 3)
            .arg(number("avsync"), 0, 'f', 3)
            .arg(previews)
            .arg(late);
    if (stream_) {
        line += QStringLiteral(" | cache %1 s, %2 MB/s%3")
                    .arg(number("demuxer-cache-duration"), 0, 'f', 1)
                    .arg(number("cache-speed") / 1'000'000.0, 0, 'f', 1)
                    .arg(player_.buffering() ? QStringLiteral(", WAITING FOR DATA")
                                             : QString());
    }
    // hwdec changes mid-file only on a fallback, which is worth seeing.
    const QString hwdec = player_.propertyString("hwdec-current");
    if (hwdec.isEmpty() || hwdec == u"no") {
        line += QStringLiteral(" | SOFTWARE DECODING");
    }
    writeLine(line);
}

void PlaybackStats::end() {
    if (!ticks_.isActive()) {
        return;
    }
    ticks_.stop();
    last_.reset();
    writeLine(QStringLiteral("%1 ended").arg(timeNow()));
}

PlaybackStats::Counters PlaybackStats::counters() const {
    return Counters{.dropped = number("frame-drop-count"),
                    .decoderDropped = number("decoder-frame-drop-count"),
                    .delayed = number("vo-delayed-frame-count"),
                    .mistimed = number("mistimed-frame-count")};
}

double PlaybackStats::number(const char* name) const {
    bool ok = false;
    const double value = player_.propertyString(QByteArray(name)).toDouble(&ok);
    return ok ? value : 0.0;
}

void PlaybackStats::writeLine(const QString& text) {
    file_.write(text.toUtf8() + QByteArrayLiteral("\n"));
    file_.flush();
}

}  // namespace halo::app
