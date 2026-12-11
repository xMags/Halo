#pragma once

#include "downloads/DownloadTypes.h"

#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QtGlobal>

#include <optional>

namespace halo::core::downloads {

// How the downloads show outside the app: the taskbar button's progress and
// a notification when one finishes. Rules only; the platform draws them.

enum class TaskbarState {
    /// Nothing left to download: the button is plain.
    None,
    /// Sizes still unknown: the bar runs without a value.
    Indeterminate,
    Normal,
    /// Everything left is paused.
    Paused,
    /// Only failed downloads are left.
    Error,
};

struct TaskbarProgress {
    TaskbarState state = TaskbarState::None;
    /// Bytes done and to do across what is left; `total` is 0 unless the
    /// state carries a value.
    quint64 completed = 0;
    quint64 total = 0;

    friend bool operator==(const TaskbarProgress&, const TaskbarProgress&) = default;
};

/// The button's progress for these records: every download not finished and
/// not on its way out counts. Running or queued work wins over paused, which
/// wins over failed; the bar is the bytes of the downloads the state is
/// about, and runs without a value while any of them has no known size.
[[nodiscard]] TaskbarProgress summarizeTaskbarProgress(const QList<Record>& records);

/// The downloads that finished since `unfinished` (the jobs last seen not
/// done) was taken, which is then brought up to date. A download counts as
/// newly finished only if it was seen unfinished first, so the ones already
/// done when the app starts, or when an account's list arrives, never
/// announce themselves.
[[nodiscard]] QStringList takeNewlyFinished(const QList<Record>& records,
                                            QSet<QString>& unfinished);

/// The line naming a finished download in its notification: the show and the
/// episode for an episode, else the title.
[[nodiscard]] QString notificationTitle(const Record& record);

/// The notification for a finished download, as the toast XML Windows reads:
/// "Ready to watch", the title, and a Play button. A click on the
/// notification itself opens Downloads. The title is escaped for XML and the
/// job is percent-encoded into the arguments, so neither can change the
/// notification's shape.
[[nodiscard]] QString readyToWatchToastXml(const QString& title, const QString& jobId);

/// What a click on that notification asked for: Play, or just to open
/// Downloads, with the job it was about.
struct ToastAnswer {
    bool play = false;
    QString jobId;

    friend bool operator==(const ToastAnswer&, const ToastAnswer&) = default;
};

/// Empty for arguments the notification did not write.
[[nodiscard]] std::optional<ToastAnswer> parseToastArguments(const QString& arguments);

}  // namespace halo::core::downloads
