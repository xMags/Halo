#pragma once

#include "models/AppData.h"
#include "mpv/MpvPlayer.h"

#include <QObject>
#include <QTimer>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

namespace halo::app {

/// One playback of one video: it opens the chosen stream in mpv, picks up at
/// the saved position, and keeps the account's watch progress current. The
/// position is staged in the outbox every few seconds and reported with every
/// report, so progress survives the window closing mid-playback, and a report
/// that fails goes out with the next one. GUI thread only.
class PlaybackSession : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the application")

    Q_PROPERTY(bool active READ active NOTIFY changed FINAL)
    Q_PROPERTY(QString title READ title NOTIFY changed FINAL)
    Q_PROPERTY(QString subtitle READ subtitle NOTIFY changed FINAL)

public:
    /// How often the position is staged and sent.
    static constexpr int kStageMilliseconds = 5000;
    static constexpr int kReportMilliseconds = 20000;
    /// Positions this close to the start are not worth resuming.
    static constexpr double kResumeMinimumSeconds = 5.0;

    PlaybackSession(AppData& data, mpv::MpvPlayer& player, QObject* parent = nullptr);

    [[nodiscard]] bool active() const noexcept { return active_; }
    [[nodiscard]] QString title() const { return title_; }
    [[nodiscard]] QString subtitle() const { return subtitle_; }
    /// What the playing video was started with (empty when nothing plays).
    [[nodiscard]] const QVariantMap& subject() const noexcept { return subject_; }

    /// `subject` is what the sources sheet was opened with; `source` is the
    /// chosen card (its `url`).
    Q_INVOKABLE void start(const QVariantMap& subject, const QVariantMap& source);
    Q_INVOKABLE void stop();

signals:
    void changed();
    /// A video with an identity started playing from `url`: its subtitles can be asked for.
    void started(const QString& type, const QString& videoId, const QString& url,
                 const QString& filename);

private:
    [[nodiscard]] core::WatchState snapshot(bool final) const;
    void stage(bool final);

    AppData& data_;
    mpv::MpvPlayer& player_;
    QTimer stageTimer_;
    QTimer reportTimer_;
    QVariantMap subject_;
    /// A subtitle file saved with a download, added once the video is in.
    QString localSubtitle_;
    bool active_ = false;
    bool seeked_ = false;
    QString title_;
    QString subtitle_;
    QString itemId_;
    QString videoId_;
    QString name_;
    std::optional<QString> poster_;
    double resumeAt_ = 0.0;
};

}  // namespace halo::app
