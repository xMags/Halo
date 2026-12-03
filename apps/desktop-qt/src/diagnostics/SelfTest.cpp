#include "diagnostics/SelfTest.h"

#include "mpv/MpvPlayer.h"

#include <QCoreApplication>
#include <QImage>
#include <QQuickWindow>
#include <QTextStream>
#include <QTimer>

namespace halo::diagnostics {

namespace {

constexpr double kCaptureAfterSeconds = 1.5;
constexpr int kSettleMilliseconds = 400;
constexpr int kTimeoutMilliseconds = 25000;

/// Share of sampled pixels that are not near-black. The test pattern fills the
/// frame with colour, so a blank or failed render scores close to zero.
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

}  // namespace

SelfTest::SelfTest(QQuickWindow& window, mpv::MpvPlayer& player, QString outputPath,
                   QObject* parent)
    : QObject(parent), window_(window), player_(player), outputPath_(std::move(outputPath)) {
    connect(&player_, &mpv::MpvPlayer::positionChanged, this, &SelfTest::onPositionChanged);
    QTimer::singleShot(kTimeoutMilliseconds, this,
                       [this] { fail(QStringLiteral("playback did not start in time")); });
}

void SelfTest::onPositionChanged() {
    if (capturing_ || player_.position() < kCaptureAfterSeconds) {
        return;
    }
    capturing_ = true;
    QTimer::singleShot(kSettleMilliseconds, this, &SelfTest::capture);
}

void SelfTest::capture() {
    const QImage frame = window_.grabWindow();
    const double visible = visibleFraction(frame);
    const bool saved = !frame.isNull() && frame.save(outputPath_);

    QTextStream out(stdout);
    out << "SELFTEST position=" << player_.position() << " duration=" << player_.duration()
        << " paused=" << player_.paused() << " hwdec=" << player_.hwdec()
        << " frame=" << frame.width() << "x" << frame.height() << " visible=" << visible
        << " saved=" << (saved ? outputPath_ : QStringLiteral("no")) << Qt::endl;

    QCoreApplication::exit(saved && visible > 0.5 ? 0 : 3);
}

void SelfTest::fail(const QString& reason) {
    if (capturing_) {
        return;
    }
    QTextStream(stdout) << "SELFTEST failed: " << reason << " (" << player_.errorText() << ")"
                        << Qt::endl;
    QCoreApplication::exit(2);
}

}  // namespace halo::diagnostics
