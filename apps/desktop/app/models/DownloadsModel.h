#pragma once

#include "downloads/DownloadService.h"
#include "models/AppData.h"
#include "models/EntryListModel.h"

#include <QAbstractListModel>
#include <QDeadlineTimer>
#include <QHash>
#include <QSet>
#include <QSortFilterProxyModel>
#include <QStandardPaths>
#include <QTimer>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <memory>

namespace halo::app {

/// The signed-in account's downloads, for the Downloads page, and the way the
/// rest of the app saves a video. Downloads belong to an account: the list is
/// that account's, and another account saving the same source gets its own
/// file. GUI thread only.
class DownloadsModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the application")

    Q_PROPERTY(int active READ active NOTIFY activeChanged FINAL)
    Q_PROPERTY(int count READ count NOTIFY countChanged FINAL)
    /// What the list shows: all, active (not yet on disk), ready or failed.
    Q_PROPERTY(int filter READ filter WRITE setFilter NOTIFY viewChanged FINAL)
    /// How many downloads each filter would show, in the same order.
    Q_PROPERTY(QVariantList filterCounts READ filterCounts NOTIFY viewChanged FINAL)
    /// The rows that pass the filter: the list the page draws.
    Q_PROPERTY(QObject* shown READ shown CONSTANT FINAL)
    /// What the page says when the filter shows nothing.
    Q_PROPERTY(QString noMatchesText READ noMatchesText NOTIFY viewChanged FINAL)
    /// Whether there are transfers (not finished downloads) to pause or resume.
    Q_PROPERTY(bool hasTransfers READ hasTransfers NOTIFY viewChanged FINAL)
    /// Every transfer that moved was stopped by "Pause all" and still is.
    Q_PROPERTY(bool allPaused READ allPaused NOTIFY viewChanged FINAL)
    /// Everything the Downloads page lays out, from the rules of
    /// `DownloadsPresentation` (Tauri's downloadsPresentation.ts):
    /// `attention`, `running`, `waiting` and `ready` (rows that pass the
    /// filter), `summary`, `statusLine`, `peak`, `bars`, `storage`,
    /// `readyHeadline`, `empty` and `noMatches`.
    Q_PROPERTY(QVariantMap page READ page NOTIFY pageChanged FINAL)
    /// The same four sections of `page` as lists whose rows keep their
    /// identity, for the page's cards: a card is updated in place as its
    /// download moves, never rebuilt, so presses, hover, focus and open menus
    /// survive the progress ticks. Each row's map is its `entry` role.
    Q_PROPERTY(QObject* attentionList READ attentionList CONSTANT FINAL)
    Q_PROPERTY(QObject* runningList READ runningList CONSTANT FINAL)
    Q_PROPERTY(QObject* waitingList READ waitingList CONSTANT FINAL)
    Q_PROPERTY(QObject* readyList READ readyList CONSTANT FINAL)
    /// Why the last download action (opening or changing the folder) failed;
    /// empty when it worked.
    Q_PROPERTY(QString actionError READ actionError NOTIFY actionErrorChanged FINAL)

public:
    enum Role {
        JobIdRole = Qt::UserRole + 1,
        TitleRole,
        SubtitleRole,
        PosterRole,
        StatusRole,
        ProgressRole,
        SizeRole,
        SpeedRole,
        FailureRole,
        VideoIdRole,
        ItemIdRole,
        CanPlayRole,
        CanRetryRole,
        EtaRole,
    };

    /// `engine` and `data` outlive this.
    DownloadsModel(core::downloads::DownloadService& engine, AppData& data,
                   QObject* parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex& parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;
    /// How many downloads are queued or transferring: the navigation pane's badge.
    [[nodiscard]] int active() const noexcept { return active_; }
    [[nodiscard]] int count() const noexcept { return static_cast<int>(rows_.size()); }
    /// The signed-in account's downloads, as the list shows them.
    [[nodiscard]] const QList<core::downloads::Record>& records() const noexcept { return rows_; }
    [[nodiscard]] int filter() const noexcept { return filter_; }
    void setFilter(int filter);
    [[nodiscard]] QVariantList filterCounts() const;
    [[nodiscard]] QObject* shown() const;
    [[nodiscard]] QString noMatchesText() const;
    [[nodiscard]] bool hasTransfers() const;
    [[nodiscard]] bool allPaused() const;
    [[nodiscard]] QVariantMap page() const { return page_; }
    [[nodiscard]] QObject* attentionList() { return &attentionList_; }
    [[nodiscard]] QObject* runningList() { return &runningList_; }
    [[nodiscard]] QObject* waitingList() { return &waitingList_; }
    [[nodiscard]] QObject* readyList() { return &readyList_; }
    [[nodiscard]] const QString& actionError() const noexcept { return actionError_; }
    /// Shows why an action failed; empty clears it.
    Q_INVOKABLE void setActionError(const QString& message);
    /// Opens the download folder in the system file manager.
    Q_INVOKABLE void openFolder();
    /// Queues every failed download a retry can fix again, whatever the
    /// filter shows.
    Q_INVOKABLE void retryFailed();
    /// Stops every transfer that moves, or restarts the ones "Pause all" stopped.
    Q_INVOKABLE void togglePauseAll();
    /// Deletes every download of the account, finished ones included.
    Q_INVOKABLE void removeAll();

    /// Saves the video a sources-sheet card names. The answer is empty when
    /// it started, else `exists` (already saved), `replace` (another source
    /// is saved: ask, then call again with `replace`), or an error message.
    Q_INVOKABLE QString save(const QVariantMap& subject, const QVariantMap& source,
                             bool replace = false);
    Q_INVOKABLE void pause(const QString& jobId);
    Q_INVOKABLE void resume(const QString& jobId);
    Q_INVOKABLE void remove(const QString& jobId);
    /// Removes a download that has not finished; a finished one stays.
    Q_INVOKABLE void cancel(const QString& jobId);
    /// Has the engine check that finished files are still on disk.
    Q_INVOKABLE void checkFiles();
    /// The file of a finished download, for playing it offline; empty when it
    /// is gone (the row then turns into a missing file).
    Q_INVOKABLE QString fileOf(const QString& jobId);
    /// Shows the download in the system file manager: its file selected where
    /// the platform can, otherwise its folder.
    Q_INVOKABLE void showInFolder(const QString& jobId) const;
    /// The sources-sheet subject a download plays under.
    Q_INVOKABLE QVariantMap subjectOf(const QString& jobId) const;
    /// The finished copy of a video, as the sources sheet's card shows it:
    /// `{jobId, plate, tag, finish, meta}`; empty when none is saved.
    Q_INVOKABLE QVariantMap copyOf(const QString& videoId) const;
    /// What plays the finished copy of a video: `{url, subtitle}`; empty when
    /// none is saved or its file is gone.
    [[nodiscard]] QVariantMap savedSourceOf(const QString& videoId);
    /// What a sources-sheet Save button says for one source of a video:
    /// `{state, label}`, `state` being `ready`, `saving` or `saved`. Only the
    /// source the video's download came from wears that download's state,
    /// matched by release file name (`releaseFile` empty matches nothing);
    /// any other source offers to save instead of it.
    Q_INVOKABLE QVariantMap saveStateOf(const QString& videoId, const QString& releaseFile) const;
    /// The saved subtitle of a finished download, or empty.
    Q_INVOKABLE QString subtitleOf(const QString& jobId) const;
    /// Whether the account already saved this video.
    Q_INVOKABLE bool saved(const QString& videoId) const;

signals:
    void activeChanged();
    void countChanged();
    void viewChanged();
    void pageChanged();
    void actionErrorChanged();
    /// `records` changed: a download moved on, or the account did.
    void recordsChanged();

private:
    [[nodiscard]] QString accountKey() const;
    /// Whether the job is one of the signed-in account's downloads.
    [[nodiscard]] bool owns(const QString& jobId) const;
    void reload();
    /// Lays out `page` again from the rows and the throughput history.
    void present();
    /// One throughput sample, taken on its own clock while anything moves.
    void sample();
    /// Finds the subtitle in the account's language for a download just
    /// started, and has the engine save it with the video.
    void saveSubtitleOf(const QString& jobId, const core::downloads::StartRequest& request,
                        const QJsonObject& stream);

    /// The pictures saved beside a finished video, as `file:` addresses
    /// (empty for none): read from disk once per download, again after the
    /// engine says it changed.
    struct SavedPictures {
        QString art;
        QString logo;
        /// The portrait poster earlier builds saved.
        QString poster;
    };
    const SavedPictures& picturesOf(const core::downloads::Record& record);
    /// Finds the 16:9 picture of a download that has none, from its title's
    /// meta, once per download.
    void askForLandscape(const core::downloads::Record& record);

    core::downloads::DownloadService& engine_;
    QHash<QString, SavedPictures> pictures_;
    QSet<QString> landscapeAsked_;
    /// When a title whose details could not be had may be asked again.
    QHash<QString, QDeadlineTimer> landscapeFailed_;
    AppData& data_;
    QList<core::downloads::Record> rows_;
    int filter_ = 0;
    /// The transfers "Pause all" stopped, so "Resume all" restarts only those.
    QSet<QString> pausedByBulk_;
    std::unique_ptr<QSortFilterProxyModel> shown_;
    int active_ = 0;
    QVariantMap page_;
    EntryListModel attentionList_{QStringLiteral("jobId"), this};
    EntryListModel runningList_{QStringLiteral("jobId"), this};
    EntryListModel waitingList_{QStringLiteral("jobId"), this};
    EntryListModel readyList_{QStringLiteral("jobId"), this};
    /// The last minute's throughput, megabytes per second, oldest first.
    QList<double> throughput_;
    QTimer sampler_;
    QString actionError_;
};

}  // namespace halo::app
