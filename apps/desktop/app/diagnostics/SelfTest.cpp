#include "diagnostics/SelfTest.h"

#include "mpv/MpvPlayer.h"
#include "theme/ThemeContext.h"
#include "diagnostics/WindowPicture.h"
#include "window/AppWindow.h"

#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScreen>
#include <QSizeF>
#include <QTextStream>

#include <algorithm>
#include <array>
#include <cmath>

namespace halo::diagnostics {

namespace {

constexpr int kTickMilliseconds = 50;
constexpr int kGeometrySteps = 50;
constexpr int kGeometrySettleMilliseconds = 450;
// How long playback runs before pacing is measured (see the frame-pacing step).
constexpr int kPacingSettleMilliseconds = 1000;
constexpr int kControlsFadeMilliseconds = 600;

/// What ends up in the report for every run, pass or fail.
constexpr std::array kReportedProperties = {
    "current-vo",
    "current-gpu-context",
    "hwdec-current",
    "video-codec",
    "video-params/w",
    "video-params/h",
    "video-params/pixelformat",
    "video-params/gamma",
    "video-params/primaries",
    "video-target-params/gamma",
    "video-target-params/primaries",
    "video-target-params/max-luma",
    "container-fps",
    "estimated-vf-fps",
    "display-fps",
    "estimated-frame-number",
    "frame-drop-count",
    "decoder-frame-drop-count",
    "mistimed-frame-count",
    "vo-delayed-frame-count",
    "sid",
};

/// Share of sampled pixels that are not near-black.
double visibleFraction(const QImage& image) {
    if (image.isNull()) {
        return 0.0;
    }
    int visible = 0;
    int sampled = 0;
    for (int y = 0; y < image.height(); y += 8) {
        for (int x = 0; x < image.width(); x += 8) {
            const QRgb pixel = image.pixel(x, y);
            ++sampled;
            if (qRed(pixel) + qGreen(pixel) + qBlue(pixel) > 60) {
                ++visible;
            }
        }
    }
    return sampled == 0 ? 0.0 : static_cast<double>(visible) / sampled;
}

/// Share of sampled pixels that differ clearly between two same-size images.
double differingFraction(const QImage& first, const QImage& second) {
    if (first.isNull() || second.isNull() || first.size() != second.size()) {
        return 0.0;
    }
    int differing = 0;
    int sampled = 0;
    for (int y = 0; y < first.height(); y += 2) {
        for (int x = 0; x < first.width(); x += 2) {
            const QRgb a = first.pixel(x, y);
            const QRgb b = second.pixel(x, y);
            ++sampled;
            if (std::abs(qRed(a) - qRed(b)) + std::abs(qGreen(a) - qGreen(b)) +
                    std::abs(qBlue(a) - qBlue(b)) >
                90) {
                ++differing;
            }
        }
    }
    return sampled == 0 ? 0.0 : static_cast<double>(differing) / sampled;
}

}  // namespace

SelfTest::SelfTest(QQuickWindow& interfaceWindow, platform::AppWindow& appWindow,
                   mpv::MpvPlayer& player, app::ThemeContext& theme, Options options,
                   QObject* parent)
    : QObject(parent),
      interfaceWindow_(interfaceWindow),
      appWindow_(appWindow),
      player_(player),
      theme_(theme),
      options_(std::move(options)) {
    QDir().mkpath(options_.outputDir);

    connect(&player_, &mpv::MpvPlayer::commandFinished, this, [this](quint64 id, int status) {
        if (id == pendingCommand_) {
            commandDone_ = true;
            commandStatus_ = status;
        }
    });

    if (options_.gallery) {
        addGallerySteps();
    } else {
        addPlaybackStep();
    }
    if (options_.gallery) {
        // Nothing plays in the gallery.
    } else if (options_.pacingSeconds > 0) {
        addPacingStep();
    } else {
        addFrameSteps();
        addSubtitleSteps();
        addControlSteps();
        addWindowSteps();
    }

    connect(&ticker_, &QTimer::timeout, this, &SelfTest::tick);
    ticker_.start(kTickMilliseconds);
}

void SelfTest::addPlaybackStep() {
    steps_.push_back({
        .name = QStringLiteral("playback-starts"),
        .timeoutMilliseconds = 25000,
        .begin = [] {},
        .poll =
            [this] {
                const bool configured =
                    player_.propertyString("vo-configured") == QLatin1String("yes");
                if (!configured || numberProperty("estimated-vf-fps") <= 0.0 ||
                    player_.position() < 1.0) {
                    return Outcome::Waiting;
                }
                detail_ = QStringLiteral("vo=%1 hwdec=%2 fps=%3")
                              .arg(player_.propertyString("current-vo"),
                                   player_.propertyString("hwdec-current"),
                                   player_.propertyString("estimated-vf-fps"));
                return Outcome::Passed;
            },
        .required = true,
    });
}

void SelfTest::addFrameSteps() {
    steps_.push_back({
        .name = QStringLiteral("pause"),
        .begin = [this] { player_.setPaused(true); },
        .poll =
            [this] {
                return player_.propertyString("pause") == QLatin1String("yes") && player_.paused()
                           ? Outcome::Passed
                           : Outcome::Waiting;
            },
    });
    steps_.push_back({
        .name = QStringLiteral("video-frame"),
        .timeoutMilliseconds = 15000,
        .begin =
            [this] {
                runCommand({QStringLiteral("screenshot-to-file"),
                            outputPath(QStringLiteral("video.png")), QStringLiteral("video")});
            },
        .poll =
            [this] {
                const Outcome command = commandOutcome();
                if (command != Outcome::Passed) {
                    return command;
                }
                const double visible =
                    visibleFraction(QImage(outputPath(QStringLiteral("video.png"))));
                detail_ = QStringLiteral("visible=%1").arg(visible, 0, 'f', 3);
                return visible > 0.5 ? Outcome::Passed : Outcome::Failed;
            },
    });
    steps_.push_back({
        .name = QStringLiteral("window-frame"),
        .begin = [] {},
        .poll =
            [this] {
                // Paused, so the controls are fading in; let them finish.
                if (stepClock_.elapsed() < kControlsFadeMilliseconds) {
                    return Outcome::Waiting;
                }
                const QImage frame = windowPicture(interfaceWindow_);
                if (frame.isNull() || !frame.save(outputPath(QStringLiteral("window.png")))) {
                    detail_ = QStringLiteral("the window could not be captured");
                    return Outcome::Failed;
                }
                // One window holds the picture and the controls: the middle
                // shows the video, and the bottom band the controls drawn
                // over it.
                const QRect middle(frame.width() / 4, frame.height() / 4, frame.width() / 2,
                                   frame.height() / 2);
                const double video = visibleFraction(frame.copy(middle));
                const QRect controls(0, frame.height() - frame.height() / 12, frame.width(),
                                     frame.height() / 12);
                const double controlsShown = visibleFraction(frame.copy(controls));
                detail_ = QStringLiteral("video=%1 controls=%2")
                              .arg(video, 0, 'f', 3)
                              .arg(controlsShown, 0, 'f', 3);
                return video > 0.5 && controlsShown > 0.05 ? Outcome::Passed : Outcome::Failed;
            },
    });
}

void SelfTest::addSubtitleSteps() {
    steps_.push_back({
        .name = QStringLiteral("subtitle-load"),
        .timeoutMilliseconds = 15000,
        .begin =
            [this] {
                if (!options_.subtitleFile.isEmpty()) {
                    runCommand({QStringLiteral("sub-add"), options_.subtitleFile,
                                QStringLiteral("select")});
                }
            },
        .poll =
            [this] {
                if (options_.subtitleFile.isEmpty()) {
                    detail_ = QStringLiteral("no --sub file given");
                    return Outcome::Skipped;
                }
                const Outcome command = commandOutcome();
                detail_ = QStringLiteral("sid=%1").arg(player_.propertyString("sid"));
                return command;
            },
    });
    steps_.push_back({
        .name = QStringLiteral("subtitle-render"),
        .timeoutMilliseconds = 15000,
        .begin =
            [this] {
                const QString track = player_.propertyString("sid");
                mark_ = track.isEmpty() || track == QLatin1String("no") ? 0.0 : 1.0;
                if (mark_ > 0.0) {
                    runCommand({QStringLiteral("screenshot-to-file"),
                                outputPath(QStringLiteral("subtitles.png")),
                                QStringLiteral("subtitles")});
                }
            },
        .poll =
            [this] {
                if (mark_ <= 0.0) {
                    detail_ = QStringLiteral("no subtitle track is selected");
                    return Outcome::Skipped;
                }
                const Outcome command = commandOutcome();
                if (command != Outcome::Passed) {
                    return command;
                }
                // Same paused frame with and without subtitles.
                const double differing =
                    differingFraction(QImage(outputPath(QStringLiteral("video.png"))),
                                      QImage(outputPath(QStringLiteral("subtitles.png"))));
                detail_ = QStringLiteral("differing=%1").arg(differing, 0, 'f', 5);
                return differing > 0.0005 ? Outcome::Passed : Outcome::Failed;
            },
    });
    steps_.push_back({
        .name = QStringLiteral("subtitle-options"),
        .begin = [] {},
        .poll =
            [this] {
                const bool applied = player_.setPropertyString("sub-scale", "1.5") &&
                                     player_.setPropertyString("sub-font", "Inter") &&
                                     player_.setPropertyString("sub-delay", "0.5") &&
                                     player_.setPropertyString("sub-border-size", "2");
                const bool readBack = std::abs(numberProperty("sub-scale") - 1.5) < 0.001 &&
                                      std::abs(numberProperty("sub-delay") - 0.5) < 0.001 &&
                                      player_.propertyString("sub-font") == QLatin1String("Inter");
                static_cast<void>(player_.setPropertyString("sub-scale", "1"));
                static_cast<void>(player_.setPropertyString("sub-delay", "0"));
                return applied && readBack ? Outcome::Passed : Outcome::Failed;
            },
    });
}

void SelfTest::addControlSteps() {
    steps_.push_back({
        .name = QStringLiteral("resume"),
        .begin =
            [this] {
                mark_ = player_.position();
                player_.setPaused(false);
            },
        .poll =
            [this] {
                return !player_.paused() && player_.position() > mark_ + 0.3 ? Outcome::Passed
                                                                             : Outcome::Waiting;
            },
    });
    steps_.push_back({
        .name = QStringLiteral("seek-absolute"),
        .timeoutMilliseconds = 15000,
        .begin =
            [this] {
                mark_ = player_.duration() > 4.0 ? std::min(20.0, player_.duration() / 2.0) : -1.0;
                if (mark_ > 0.0) {
                    player_.seekAbsolute(mark_);
                }
            },
        .poll =
            [this] {
                if (mark_ < 0.0) {
                    detail_ = QStringLiteral("this source has no duration to seek in");
                    return Outcome::Skipped;
                }
                detail_ = QStringLiteral("asked=%1 at=%2").arg(mark_).arg(player_.position());
                // A plain seek lands on the keyframe before the target.
                return stepClock_.elapsed() > 400 && player_.position() > mark_ - 3.0 &&
                               player_.position() < mark_ + 3.0
                           ? Outcome::Passed
                           : Outcome::Waiting;
            },
    });
    steps_.push_back({
        .name = QStringLiteral("seek-relative"),
        .timeoutMilliseconds = 15000,
        .begin =
            [this] {
                mark_ = player_.duration() > 40.0 ? player_.position() : -1.0;
                if (mark_ >= 0.0) {
                    player_.seekRelative(10.0);
                }
            },
        .poll =
            [this] {
                if (mark_ < 0.0) {
                    detail_ = QStringLiteral("this source is too short for a 10 second step");
                    return Outcome::Skipped;
                }
                detail_ = QStringLiteral("from=%1 at=%2").arg(mark_).arg(player_.position());
                return stepClock_.elapsed() > 400 && player_.position() > mark_ + 6.0 &&
                               player_.position() < mark_ + 14.0
                           ? Outcome::Passed
                           : Outcome::Waiting;
            },
    });
    steps_.push_back({
        .name = QStringLiteral("volume"),
        .begin = [this] { player_.setVolume(40.0); },
        .poll =
            [this] {
                if (std::abs(numberProperty("volume") - 40.0) > 0.01 ||
                    std::abs(player_.volume() - 40.0) > 0.01) {
                    return Outcome::Waiting;
                }
                player_.setVolume(100.0);
                return Outcome::Passed;
            },
    });
    steps_.push_back({
        .name = QStringLiteral("mute"),
        .begin = [this] { player_.setMuted(true); },
        .poll =
            [this] {
                if (player_.propertyString("mute") != QLatin1String("yes") || !player_.muted()) {
                    return Outcome::Waiting;
                }
                player_.setMuted(false);
                return Outcome::Passed;
            },
    });
    steps_.push_back({
        .name = QStringLiteral("speed"),
        .begin = [this] { player_.setSpeed(1.5); },
        .poll =
            [this] {
                if (std::abs(numberProperty("speed") - 1.5) > 0.001 ||
                    std::abs(player_.speed() - 1.5) > 0.001) {
                    return Outcome::Waiting;
                }
                player_.setSpeed(1.0);
                return Outcome::Passed;
            },
    });
}

void SelfTest::addWindowSteps() {
    steps_.push_back({
        .name = QStringLiteral("video-under-title-bar"),
        .begin = [] {},
        .poll =
            [this] {
                QString why;
                const bool placed = videoCoversItsArea(why);
                detail_ = why;
                return placed ? Outcome::Passed : Outcome::Waiting;
            },
    });
    steps_.push_back({
        .name = QStringLiteral("window-geometry"),
        .timeoutMilliseconds = kGeometrySteps * kGeometrySettleMilliseconds + 10000,
        .begin =
            [this] {
                geometryIndex_ = -1;
                geometryMisaligned_ = 0;
                const QScreen* const screen = interfaceWindow_.screen();
                // Physical pixels: that is what the host frame is placed in.
                const QRect available = screen->availableGeometry();
                const double ratio = screen->devicePixelRatio();
                geometryArea_ = QRect(static_cast<int>(available.x() * ratio),
                                      static_cast<int>(available.y() * ratio),
                                      static_cast<int>(available.width() * ratio),
                                      static_cast<int>(available.height() * ratio));
                mark_ = -static_cast<double>(kGeometrySettleMilliseconds);
            },
        .poll =
            [this] {
                if (static_cast<double>(stepClock_.elapsed()) - mark_ <
                    kGeometrySettleMilliseconds) {
                    return Outcome::Waiting;
                }
                mark_ = static_cast<double>(stepClock_.elapsed());
                // Judge the step that has had time to settle, then move on.
                QString why;
                if (geometryIndex_ >= 0 && !videoCoversItsArea(why)) {
                    ++geometryMisaligned_;
                }
                ++geometryIndex_;
                if (geometryIndex_ < kGeometrySteps) {
                    applyGeometryStep(geometryIndex_);
                    return Outcome::Waiting;
                }
                detail_ = QStringLiteral("steps=%1 misaligned=%2")
                              .arg(kGeometrySteps)
                              .arg(geometryMisaligned_);
                return geometryMisaligned_ == 0 ? Outcome::Passed : Outcome::Failed;
            },
    });
}

void SelfTest::addPacingStep() {
    steps_.push_back({
        .name = QStringLiteral("frame-pacing"),
        .timeoutMilliseconds = options_.pacingSeconds * 1000 + kPacingSettleMilliseconds + 10000,
        .begin = [this] { pacingBaseline_.reset(); },
        .poll =
            [this] {
                const auto counters = [this] {
                    return PacingCounters{numberProperty("estimated-frame-number"),
                                          numberProperty("frame-drop-count"),
                                          numberProperty("vo-delayed-frame-count"),
                                          numberProperty("mistimed-frame-count")};
                };
                // Playback settles first: mpv's first frame waits on the
                // first render call after the video is configured, and what
                // it drops there is before anything is shown. Pacing is what
                // happens after.
                if (!pacingBaseline_) {
                    if (stepClock_.elapsed() < kPacingSettleMilliseconds) {
                        return Outcome::Waiting;
                    }
                    pacingBaseline_ = counters();
                    stepClock_.restart();
                    return Outcome::Waiting;
                }
                if (stepClock_.elapsed() < qint64{options_.pacingSeconds} * 1000) {
                    return Outcome::Waiting;
                }
                const PacingCounters end = counters();
                const double frames = end.frames - pacingBaseline_->frames;
                const double dropped = end.dropped - pacingBaseline_->dropped;
                const double delayed = end.delayed - pacingBaseline_->delayed;
                const double mistimed = end.mistimed - pacingBaseline_->mistimed;
                const double share = frames > 0.0 ? (dropped + delayed) / frames : 1.0;
                detail_ = QStringLiteral("frames=%1 dropped=%2 delayed=%3 mistimed=%4 share=%5 "
                                         "(at start: dropped=%6 delayed=%7)")
                              .arg(frames)
                              .arg(dropped)
                              .arg(delayed)
                              .arg(mistimed)
                              .arg(share, 0, 'f', 5)
                              .arg(pacingBaseline_->dropped)
                              .arg(pacingBaseline_->delayed);
                return share < 0.001 ? Outcome::Passed : Outcome::Failed;
            },
    });
}

void SelfTest::addGallerySteps() {
    for (const bool dark : {true, false}) {
        for (const int contentWidth : {900, 1200, 1600}) {
            addGalleryShot(dark, contentWidth);
        }
    }
    for (const bool dark : {true, false}) {
        for (const char* const overlay : {"menu", "context", "combo", "dialog"}) {
            addGalleryOverlayShot(dark, QString::fromLatin1(overlay));
        }
    }
}

void SelfTest::addGalleryOverlayShot(bool dark, const QString& overlay) {
    const QString name = QStringLiteral("gallery-%1-%2")
                             .arg(dark ? QStringLiteral("dark") : QStringLiteral("light"), overlay);
    const auto showOverlay = [this](const QString& which) {
        QObject* const gallery = interfaceWindow_.findChild<QObject*>(QStringLiteral("gallery"));
        return gallery != nullptr &&
               QMetaObject::invokeMethod(gallery, "showOverlay", Q_ARG(QVariant, which));
    };
    steps_.push_back({
        .name = name,
        .timeoutMilliseconds = 10000,
        .begin =
            [this, dark, overlay, showOverlay] {
                theme_.setChoice(dark ? app::ThemeContext::Choice::Dark
                                      : app::ThemeContext::Choice::Light);
                galleryOverlayShown_ = showOverlay(overlay);
            },
        .poll =
            [this, name, showOverlay] {
                if (!galleryOverlayShown_) {
                    detail_ = QStringLiteral("the gallery is not showing");
                    return Outcome::Failed;
                }
                // Long enough for the overlay's opening animation to end.
                if (stepClock_.elapsed() < 700) {
                    return Outcome::Waiting;
                }
                const QImage shot = windowPicture(interfaceWindow_);
                showOverlay(QString());
                if (shot.isNull() || !shot.save(outputPath(name + QStringLiteral(".png")))) {
                    detail_ = QStringLiteral("could not save the picture");
                    return Outcome::Failed;
                }
                return Outcome::Passed;
            },
    });
}

void SelfTest::addGalleryShot(bool dark, int contentWidth) {
    const QString name = QStringLiteral("gallery-%1-%2")
                             .arg(dark ? QStringLiteral("dark") : QStringLiteral("light"))
                             .arg(contentWidth);
    // Places the host frame, in physical pixels, at the current trial width.
    const auto placeFrame = [this] {
        const double ratio = interfaceWindow_.effectiveDevicePixelRatio();
        const QRect available = interfaceWindow_.screen()->availableGeometry();
        appWindow_.setFrame(
            QRect(static_cast<int>(available.x() * ratio) + 20,
                  static_cast<int>(available.y() * ratio) + 20, galleryFrameWidth_,
                  static_cast<int>(std::min(1000, available.height() - 60) * ratio)));
    };
    steps_.push_back({
        .name = name,
        .timeoutMilliseconds = 20000,
        .begin =
            [this, dark, contentWidth, placeFrame] {
                theme_.setChoice(dark ? app::ThemeContext::Choice::Dark
                                      : app::ThemeContext::Choice::Light);
                appWindow_.setFullscreen(false);
                appWindow_.setMaximized(false);
                galleryFrameWidth_ = static_cast<int>(
                    std::lround(contentWidth * interfaceWindow_.effectiveDevicePixelRatio()));
                galleryCorrections_ = 0;
                placeFrame();
            },
        .poll =
            [this, name, contentWidth, placeFrame] {
                if (stepClock_.elapsed() < 500) {
                    return Outcome::Waiting;
                }
                // The width asked for is the content column's, which is
                // narrower than the frame by the window borders and the
                // navigation pane: widen the frame by what a try fell short.
                const QQuickItem* const host =
                    interfaceWindow_.findChild<QQuickItem*>(QStringLiteral("contentHost"));
                if (host == nullptr) {
                    detail_ = QStringLiteral("the shell is not showing");
                    return Outcome::Failed;
                }
                const double ratio = interfaceWindow_.effectiveDevicePixelRatio();
                const int wanted = contentWidth;
                const int actual = static_cast<int>(std::lround(host->width()));
                if (actual != wanted && galleryCorrections_ < 4) {
                    ++galleryCorrections_;
                    galleryFrameWidth_ += static_cast<int>(std::lround((wanted - actual) * ratio));
                    placeFrame();
                    stepClock_.restart();
                    return Outcome::Waiting;
                }

                QQuickItem* const flick =
                    interfaceWindow_.findChild<QQuickItem*>(QStringLiteral("galleryFlick"));
                if (flick == nullptr) {
                    detail_ = QStringLiteral("the gallery is not showing");
                    return Outcome::Failed;
                }
                // One picture per screenful, top to bottom.
                const double pageHeight = flick->height();
                const double contentHeight = flick->property("contentHeight").toDouble();
                const int pages = std::clamp(
                    static_cast<int>(std::ceil(contentHeight / std::max(1.0, pageHeight))), 1, 12);
                for (int page = 0; page < pages; ++page) {
                    const double top = page * pageHeight;
                    flick->setProperty("contentY",
                                       std::max(0.0, std::min(top, contentHeight - pageHeight)));
                    const QImage shot = windowPicture(interfaceWindow_);
                    if (shot.isNull() ||
                        !shot.save(outputPath(QStringLiteral("%1-p%2.png").arg(name).arg(page)))) {
                        detail_ = QStringLiteral("could not save page %1").arg(page);
                        return Outcome::Failed;
                    }
                }
                flick->setProperty("contentY", 0.0);
                detail_ = QStringLiteral("content=%1 window=%2 pages=%3")
                              .arg(actual)
                              .arg(interfaceWindow_.width())
                              .arg(pages);
                return actual == wanted ? Outcome::Passed : Outcome::Failed;
            },
    });
}

bool SelfTest::videoCoversItsArea(QString& why) const {
    const QQuickItem* const video =
        interfaceWindow_.findChild<QQuickItem*>(QStringLiteral("videoSurface"));
    if (video == nullptr) {
        why = QStringLiteral("no video item");
        return false;
    }
    // Under the app's title bar while windowed, the whole window in
    // fullscreen, and always the window's full width and the rest of its
    // height.
    const double top = appWindow_.drawsTitleBar() && !appWindow_.fullscreen()
                           ? interfaceWindow_.property("titleBarHeight").toDouble()
                           : 0.0;
    // Compare in the video item's coordinates. At 125% an 898 px area
    // is 718.4 logical pixels, even though QWindow reports 718. Also
    // check the window so a stale physical size cannot pass on its own.
    const QSizeF client =
        QSizeF(appWindow_.physicalSize()) / interfaceWindow_.effectiveDevicePixelRatio();
    const QRectF expected(0.0, top, client.width(), client.height() - top);
    const QRectF actual(video->x(), video->y(), video->width(), video->height());
    why = QStringLiteral("video=%1,%2 %3x%4 expected=%5,%6 %7x%8 window=%9x%10")
              .arg(actual.x())
              .arg(actual.y())
              .arg(actual.width())
              .arg(actual.height())
              .arg(expected.x())
              .arg(expected.y())
              .arg(expected.width())
              .arg(expected.height())
              .arg(interfaceWindow_.width())
              .arg(interfaceWindow_.height());
    return !client.isEmpty() && client.toSize() == interfaceWindow_.size() && actual == expected;
}

void SelfTest::applyGeometryStep(int index) {
    const int shift = (index * 37) % 160;
    const QRect small(geometryArea_.x() + 40 + shift, geometryArea_.y() + 40 + shift / 2,
                      std::min(1000, geometryArea_.width() - 240),
                      std::min(640, geometryArea_.height() - 160));
    const QRect large(geometryArea_.x() + 20 + shift / 2, geometryArea_.y() + 20,
                      std::min(1500, geometryArea_.width() - 120),
                      std::min(860, geometryArea_.height() - 80));
    switch (index % 6) {
    case 0:
        appWindow_.setFrame(small);
        break;
    case 1:
        appWindow_.setFrame(large);
        break;
    case 2:
        appWindow_.setMaximized(true);
        break;
    case 3:
        appWindow_.setMaximized(false);
        break;
    case 4:
        appWindow_.setFullscreen(true);
        break;
    default:
        appWindow_.setFullscreen(false);
        break;
    }
}

void SelfTest::tick() {
    if (current_ >= steps_.size()) {
        finish();
        return;
    }
    const Step& step = steps_[current_];
    if (!begun_) {
        begun_ = true;
        detail_.clear();
        stepClock_.start();
        step.begin();
        return;
    }

    Outcome outcome = step.poll();
    if (outcome == Outcome::Waiting) {
        if (stepClock_.elapsed() < step.timeoutMilliseconds) {
            return;
        }
        outcome = Outcome::Failed;
        detail_ = QStringLiteral("timed out. %1").arg(detail_);
    }
    record(step, outcome);
    begun_ = false;
    ++current_;
    if (outcome == Outcome::Failed && step.required) {
        current_ = steps_.size();
    }
}

const char* SelfTest::outcomeName(Outcome outcome) {
    switch (outcome) {
    case Outcome::Passed:
        return "passed";
    case Outcome::Failed:
        return "failed";
    case Outcome::Skipped:
        return "skipped";
    case Outcome::Waiting:
        break;
    }
    return "waiting";
}

void SelfTest::record(const Step& step, Outcome outcome) {
    if (outcome == Outcome::Failed) {
        ++failed_;
    }
    results_.append(QJsonObject{
        {QStringLiteral("step"), step.name},
        {QStringLiteral("outcome"), QString::fromLatin1(outcomeName(outcome))},
        {QStringLiteral("detail"), detail_},
        {QStringLiteral("milliseconds"), stepClock_.elapsed()},
    });
    QTextStream(stdout) << "  " << outcomeName(outcome) << "  " << step.name << "  " << detail_
                        << Qt::endl;
}

void SelfTest::finish() {
    ticker_.stop();

    QJsonObject properties;
    for (const char* const name : kReportedProperties) {
        properties.insert(QString::fromLatin1(name), player_.propertyString(name));
    }
    const QJsonObject report{
        {QStringLiteral("steps"), results_},
        {QStringLiteral("failed"), failed_},
        {QStringLiteral("mpv"), properties},
    };
    QFile file(outputPath(QStringLiteral("selftest.json")));
    const bool written =
        file.open(QIODevice::WriteOnly) && file.write(QJsonDocument(report).toJson()) > 0;

    QTextStream(stdout) << "SELFTEST steps=" << results_.size() << " failed=" << failed_
                        << " report=" << (written ? file.fileName() : QStringLiteral("not written"))
                        << Qt::endl;
    emit finished(failed_ == 0 && written ? 0 : 3);
}

void SelfTest::runCommand(const QStringList& arguments) {
    commandDone_ = false;
    commandStatus_ = 0;
    pendingCommand_ = player_.commandAsync(arguments);
    if (pendingCommand_ == 0) {
        commandDone_ = true;
        commandStatus_ = -1;
    }
}

SelfTest::Outcome SelfTest::commandOutcome() const {
    if (!commandDone_) {
        return Outcome::Waiting;
    }
    return commandStatus_ >= 0 ? Outcome::Passed : Outcome::Failed;
}

QString SelfTest::outputPath(const QString& fileName) const {
    return QDir(options_.outputDir).absoluteFilePath(fileName);
}

double SelfTest::numberProperty(const char* name) const {
    return player_.propertyString(name).toDouble();
}

}  // namespace halo::diagnostics
