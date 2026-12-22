#pragma once

#include "models/AppData.h"
#include "models/PlaybackGate.h"
#include "mpv/MpvPlayer.h"

#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <functional>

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
    /// The show an episode belongs to; empty for a film.
    Q_PROPERTY(QString showName READ showName NOTIFY changed FINAL)
    /// Set (`title`, `text`) when the link answered with a clip that says the
    /// file is not ready, instead of the file: it is not played.
    Q_PROPERTY(QVariantMap notReady READ notReady NOTIFY changed FINAL)
    /// Set (`title`, `text`, `takeOvers`, ...) when the server said this may
    /// not play now, or another screen took over: nothing plays behind it.
    Q_PROPERTY(QVariantMap refusal READ refusal NOTIFY changed FINAL)
    /// What the playing video was started with: the sources sheet's subject.
    Q_PROPERTY(QVariantMap subject READ subject NOTIFY changed FINAL)

public:
    /// How often the position is staged and sent.
    static constexpr int kStageMilliseconds = 5000;
    static constexpr int kReportMilliseconds = 20000;
    /// How long a saved position waits for the video's length once the file
    /// is in, before it is resumed without it.
    static constexpr int kLengthWaitMilliseconds = 3000;

    /// The download folders, resolved, that a saved file must lie in.
    using SavedRoots = std::function<QStringList()>;
    /// Whether a video opens at its saved position (the device's choice),
    /// read at each start.
    using ResumesSaved = std::function<bool()>;

    /// Only web addresses and files inside `savedRoots` are ever opened.
    PlaybackSession(AppData& data, mpv::MpvPlayer& player, SavedRoots savedRoots,
                    ResumesSaved resumesSaved, QObject* parent = nullptr);

    [[nodiscard]] bool active() const noexcept { return active_; }
    [[nodiscard]] QString title() const { return title_; }
    [[nodiscard]] QString subtitle() const { return subtitle_; }
    [[nodiscard]] QString showName() const {
        return subject_.value(QStringLiteral("showName")).toString();
    }
    [[nodiscard]] QVariantMap notReady() const { return notReady_; }
    [[nodiscard]] QVariantMap refusal() const { return refusal_; }
    /// Nothing moves: paused, or a card ("not ready", refused, a failed load
    /// or a stream cut short) stands in the video's place. mpv is not paused
    /// behind those.
    [[nodiscard]] bool resting() const;
    /// What the playing video was started with (empty when nothing plays).
    [[nodiscard]] const QVariantMap& subject() const noexcept { return subject_; }

    /// `subject` is what the sources sheet was opened with; `source` is the
    /// chosen card (its `url`).
    Q_INVOKABLE void start(const QVariantMap& subject, const QVariantMap& source);
    Q_INVOKABLE void stop();
    /// Saves where the viewer is now and gives up this screen's place, for
    /// the app closing, which ends playback without `stop`.
    void prepareToClose();
    /// Starts the last source again (after a not-ready clip). Nothing when
    /// nothing was started.
    Q_INVOKABLE void retry();
    /// Stops the screen `screenId` and plays here instead, from where this
    /// one was.
    Q_INVOKABLE void takeOver(const QString& screenId);

signals:
    void changed();
    /// Any video is being opened from `url`, a pasted link or magnet file
    /// too (its ids are then empty): what belonged to the last one is over.
    /// `savedSubtitle` is the subtitle file saved beside a downloaded video
    /// (checked to lie in a download folder), else empty.
    void opened(const QString& type, const QString& videoId, const QString& url,
                const QString& filename, const QStringList& headerLines, const QString& itemId,
                const QString& savedSubtitle);
    /// A video with an identity started playing from `url`: its subtitles can be asked for.
    void started(const QString& type, const QString& videoId, const QString& url,
                 const QString& filename, const QStringList& headerLines, const QString& itemId);

private:
    /// What a start asks for beyond its subject and source.
    struct StartOptions {
        QString takeOver;
        /// Where to play from, in place of the saved position.
        std::optional<double> resumeAt;
    };
    /// A stream ready to open.
    struct Stream {
        QString url;
        QStringList headerLines;
        QString filename;
        /// The size the add-on declared for the file.
        std::optional<qint64> declaredBytes;
    };

    void startWith(const QVariantMap& subject, const QVariantMap& source,
                   const StartOptions& options);
    void refuse(const core::PlaybackNotice& notice);
    void onTakenOver(const core::PlaybackNotice& notice);
    /// Opens the stream unless it turns out to be a "not ready" clip.
    void openUnlessNotReady(const Stream& stream);
    /// Calls that look at the link off: its video no longer opens.
    void dropProbe();
    [[nodiscard]] core::WatchState snapshot(bool final) const;
    void stage(bool final);
    /// Seeks to the saved position once, when `core::resumeStep` says so.
    void resumeOnce();

    /// Opens the file in the player and announces it.
    void open(const QString& url, const QStringList& headerLines, const QString& filename);

    AppData& data_;
    mpv::MpvPlayer& player_;
    SavedRoots savedRoots_;
    ResumesSaved resumesSaved_;
    QVariantMap notReady_;
    QVariantMap refusal_;
    PlaybackGate gate_;
    std::shared_ptr<core::HttpCall> probe_;
    quint64 startGeneration_ = 0;
    QTimer stageTimer_;
    QTimer reportTimer_;
    QVariantMap subject_;
    /// The source `start` was last given, for `retry`.
    QVariantMap source_;
    /// A subtitle file saved with a download, for `PlayerTracks` to add.
    QString localSubtitle_;
    bool active_ = false;
    bool seeked_ = false;
    /// The current file is in (its `fileLoaded` came); its length may not be.
    bool fileIn_ = false;
    /// Bounds the wait for the length; `lengthWaitOver_` once it has run out.
    QTimer lengthWait_;
    bool lengthWaitOver_ = false;
    QString title_;
    QString subtitle_;
    QString itemId_;
    QString videoId_;
    QString name_;
    std::optional<QString> poster_;
    double resumeAt_ = 0.0;
};

}  // namespace halo::app
