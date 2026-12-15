#include "models/ScrubPreview.h"
#include "mpv/MpvPlayer.h"

#include <QByteArray>
#include <QFile>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <clocale>
#include <cstdint>
#include <memory>

namespace {

void appendLittleEndian(QByteArray& out, std::uint32_t value, int bytes) {
    for (int index = 0; index < bytes; ++index) {
        out.append(static_cast<char>((value >> (8 * index)) & 0xFFU));
    }
}

/// A silent mono 8 kHz WAV `seconds` long: a seekable file of known length.
QString writeSilence(const QTemporaryDir& dir, int seconds) {
    constexpr std::uint32_t kRate = 8000;
    const std::uint32_t dataBytes = kRate * 2U * static_cast<std::uint32_t>(seconds);
    QByteArray wav;
    wav.append("RIFF");
    appendLittleEndian(wav, 36U + dataBytes, 4);
    wav.append("WAVEfmt ");
    appendLittleEndian(wav, 16, 4);
    appendLittleEndian(wav, 1, 2);  // PCM
    appendLittleEndian(wav, 1, 2);  // mono
    appendLittleEndian(wav, kRate, 4);
    appendLittleEndian(wav, kRate * 2U, 4);
    appendLittleEndian(wav, 2, 2);
    appendLittleEndian(wav, 16, 2);
    wav.append("data");
    appendLittleEndian(wav, dataBytes, 4);
    wav.append(QByteArray(static_cast<qsizetype>(dataBytes), '\0'));
    const QString path = dir.filePath(QStringLiteral("clip.wav"));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(wav) != wav.size()) {
        return {};
    }
    return path;
}

constexpr double kLengthSeconds = 30.0;

}  // namespace

// The player's seek bar, under a real pointer: a drag or a click seeks once,
// to where the pointer let go, never back to where playback was.
class SeekBarTest : public QObject {
    Q_OBJECT

private:
    QTemporaryDir dir_;
    QQmlEngine engine_;
    std::unique_ptr<halo::mpv::MpvPlayer> player_;
    std::unique_ptr<halo::app::ScrubPreview> preview_;
    std::unique_ptr<QQuickWindow> window_;
    QQuickItem* bar_ = nullptr;

    /// The window point over the track at `fraction` of the file.
    [[nodiscard]] QPoint at(double fraction) const {
        const double left = bar_->property("leftPadding").toDouble();
        const double width = bar_->property("availableWidth").toDouble();
        const QPointF local(left + fraction * width, bar_->height() / 2);
        return bar_->mapToScene(local).toPoint();
    }

private slots:
    void initTestCase() {
        // As the app does at its start: libmpv refuses to start unless
        // numbers are read the C way, and Qt set the system's locale.
        std::setlocale(LC_NUMERIC, "C");
        QStandardPaths::setTestModeEnabled(true);
        QVERIFY(dir_.isValid());
    }

    void init() {
        const QString file = writeSilence(dir_, static_cast<int>(kLengthSeconds));
        QVERIFY(!file.isEmpty());
        player_ = std::make_unique<halo::mpv::MpvPlayer>([] { return false; });
        QVERIFY2(player_->available(), qPrintable(player_->errorText()));
        QVERIFY(player_->setPropertyString("ao", "null"));
        player_->loadFile(file);
        QTRY_VERIFY(player_->duration() > kLengthSeconds - 1.0);
        player_->setPaused(true);
        QTRY_VERIFY(player_->paused());
        player_->seekAbsolute(0.0);
        QTRY_VERIFY(player_->position() < 0.2 && player_->intendedPosition() < 0.2);
        // No libmpv for the hover pictures: the card asks, nothing answers.
        preview_ = std::make_unique<halo::app::ScrubPreview>(nullptr);

        QQmlComponent component(&engine_);
        component.setData(R"(
import QtQuick
import Halo.App
import Halo.Ui
Window {
    id: window
    required property MpvPlayer player
    required property ScrubPreview preview
    width: 640
    height: 240
    visible: true
    PlayerSeekBar {
        objectName: "bar"
        x: 20
        y: 160
        width: 600
        player: window.player
        scrubPreview: window.preview
        formatTime: seconds => ""
    }
}
)",
                          QUrl());
        QObject* const created = component.createWithInitialProperties(
            {{QStringLiteral("player"), QVariant::fromValue(player_.get())},
             {QStringLiteral("preview"), QVariant::fromValue(preview_.get())}});
        window_.reset(qobject_cast<QQuickWindow*>(created));
        QVERIFY2(window_, qPrintable(component.errorString()));
        QVERIFY(QTest::qWaitForWindowExposed(window_.get()));
        bar_ = window_->findChild<QQuickItem*>(QStringLiteral("bar"));
        QVERIFY(bar_);
        QTRY_VERIFY(bar_->isEnabled());
    }

    void cleanup() {
        window_.reset();
        preview_.reset();
        player_.reset();
    }

    void aDragSeeksToWhereItLetGo() {
        QTest::mousePress(window_.get(), Qt::LeftButton, {}, at(0.0));
        for (int step = 1; step <= 10; ++step) {
            QTest::mouseMove(window_.get(), at(0.07 * step));
            // Playback reports its place meanwhile; the knob must not follow it.
            QTest::qWait(30);
        }
        QTest::mouseRelease(window_.get(), Qt::LeftButton, {}, at(0.7));
        QTRY_VERIFY2(qAbs(player_->position() - 0.7 * kLengthSeconds) < 0.25,
                     qPrintable(QString::number(player_->position())));
        QTRY_VERIFY(qAbs(bar_->property("value").toDouble() - 0.7 * kLengthSeconds) < 0.25);
    }

    void aShakyClickSeeksToWhereItLetGo() {
        // A click whose pointer wanders a pixel or two before it lifts.
        QTest::mousePress(window_.get(), Qt::LeftButton, {}, at(0.4));
        QTest::mouseMove(window_.get(), at(0.4) + QPoint(2, 0));
        QTest::mouseRelease(window_.get(), Qt::LeftButton, {}, at(0.4) + QPoint(2, 0));
        QTRY_VERIFY2(qAbs(player_->position() - 0.4 * kLengthSeconds) < 0.25,
                     qPrintable(QString::number(player_->position())));
    }

    void aClickOnTheKnobStaysWhereItIs() {
        player_->seekAbsolute(12.0);
        QTRY_VERIFY(qAbs(player_->position() - 12.0) < 0.5 &&
                    qAbs(player_->intendedPosition() - player_->position()) < 0.01);
        QTRY_VERIFY(qAbs(bar_->property("value").toDouble() - player_->position()) < 0.01);
        const double before = player_->position();
        const double secondsPerPixel = bar_->property("to").toDouble() /
                                       bar_->property("availableWidth").toDouble();
        QTest::mouseClick(window_.get(), Qt::LeftButton, {}, at(before / bar_->property("to").toDouble()));
        // What the bar asked for, before mpv lands it on the file's own
        // blocks: within the pixel the knob's centre falls in.
        QVERIFY2(qAbs(player_->intendedPosition() - before) <= secondsPerPixel,
                 qPrintable(QStringLiteral("before %1, asked %2")
                                .arg(before)
                                .arg(player_->intendedPosition())));
    }
};

QTEST_MAIN(SeekBarTest)
#include "tst_seek_bar.moc"
