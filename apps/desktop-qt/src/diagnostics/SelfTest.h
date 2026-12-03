#pragma once

#include <QObject>
#include <QString>

class QQuickWindow;

namespace halo::mpv {
class MpvPlayer;
}

namespace halo::diagnostics {

/// Headless check for the video path: waits until playback has advanced,
/// grabs the window (video plus QML overlay), saves it as a PNG, prints one
/// result line and exits the application. Exit code 0 means a frame with
/// visible video was captured; the line carries the numbers.
class SelfTest : public QObject {
    Q_OBJECT

public:
    SelfTest(QQuickWindow& window, mpv::MpvPlayer& player, QString outputPath,
             QObject* parent = nullptr);

private:
    void onPositionChanged();
    void capture();
    void fail(const QString& reason);

    QQuickWindow& window_;
    mpv::MpvPlayer& player_;
    QString outputPath_;
    bool capturing_ = false;
};

}  // namespace halo::diagnostics
