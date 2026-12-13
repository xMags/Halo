#pragma once

#include <QElapsedTimer>
#include <QJsonArray>
#include <QObject>
#include <QRect>
#include <QString>
#include <QTimer>

#include <functional>
#include <optional>
#include <vector>

class QQuickWindow;

namespace halo::mpv {
class MpvPlayer;
}
namespace halo::platform {
class AppWindow;
}
namespace halo::app {
class ThemeContext;
}

namespace halo::diagnostics {

/// Scripted checks of the video path and the window, run inside the real
/// app: it plays, pauses, seeks, moves and resizes the windows, saves a video
/// frame and the interface window as images, writes `selftest.json` into the
/// output folder, prints one summary line and exits. Exit code 0 means every
/// check that ran passed.
///
/// The video frame comes from mpv itself (`screenshot-to-file`), because the
/// video lives in mpv's own window and is not part of the Qt Quick scene.
class SelfTest : public QObject {
    Q_OBJECT

public:
    struct Options {
        QString outputDir;
        /// Loaded while playing to check external subtitles; empty to skip.
        QString subtitleFile;
        /// Above zero: only play for this long and report frame timing.
        int pacingSeconds = 0;
        /// Only save pictures of the control gallery, in both themes and at
        /// three content widths.
        bool gallery = false;
    };

    SelfTest(QQuickWindow& interfaceWindow, platform::AppWindow& appWindow, mpv::MpvPlayer& player,
             app::ThemeContext& theme, Options options, QObject* parent = nullptr);

signals:
    void finished(int exitCode);

private:
    enum class Outcome { Waiting, Passed, Failed, Skipped };

    struct Step {
        QString name;
        int timeoutMilliseconds = 5000;
        /// Runs once when the step starts.
        std::function<void()> begin;
        /// Polled until it stops answering `Waiting`; may set `detail_`.
        std::function<Outcome()> poll;
        /// A failure here ends the run: nothing after it could be trusted.
        bool required = false;
    };

    void addPlaybackStep();
    void addControlSteps();
    void addFrameSteps();
    void addSubtitleSteps();
    void addWindowSteps();
    void addPacingStep();
    void addGallerySteps();
    void addGalleryShot(bool dark, int contentWidth);
    void addGalleryOverlayShot(bool dark, const QString& overlay);

    [[nodiscard]] static const char* outcomeName(Outcome outcome);

    void tick();
    void record(const Step& step, Outcome outcome);
    void finish();

    void runCommand(const QStringList& arguments);
    [[nodiscard]] Outcome commandOutcome() const;
    [[nodiscard]] QString outputPath(const QString& fileName) const;
    [[nodiscard]] double numberProperty(const char* name) const;
    void applyGeometryStep(int index);
    /// Whether the video item fills the window below the title bar (all of
    /// it in fullscreen); `why` gets both rectangles.
    [[nodiscard]] bool videoCoversItsArea(QString& why) const;

    QQuickWindow& interfaceWindow_;
    platform::AppWindow& appWindow_;
    /// mpv's frame counters when pacing started to count.
    struct PacingCounters {
        double frames = 0.0;
        double dropped = 0.0;
        double delayed = 0.0;
        double mistimed = 0.0;
    };
    std::optional<PacingCounters> pacingBaseline_;
    mpv::MpvPlayer& player_;
    app::ThemeContext& theme_;
    Options options_;

    std::vector<Step> steps_;
    std::size_t current_ = 0;
    bool begun_ = false;
    QElapsedTimer stepClock_;
    QTimer ticker_;
    QString detail_;
    QJsonArray results_;
    int failed_ = 0;

    quint64 pendingCommand_ = 0;
    bool commandDone_ = true;
    int commandStatus_ = 0;

    double mark_ = 0.0;
    int geometryIndex_ = -1;
    int geometryMisaligned_ = 0;
    QRect geometryArea_;
    int galleryFrameWidth_ = 0;
    int galleryCorrections_ = 0;
    bool galleryOverlayShown_ = false;
};

}  // namespace halo::diagnostics
