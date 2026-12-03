#pragma once

#include <QDateTime>
#include <QString>

namespace halo::core {

/// A local record of what took the app down: unhandled exceptions, fatal Qt
/// messages and terminations.
///
/// Release builds have no console, so without this a crash leaves no trace
/// anywhere. The file stays on this machine, in the app's log folder, and
/// holds no URLs or account data: only what failed, where and when. The same
/// behaviour as the Tauri app's `crash_log.rs`.
class CrashLog {
public:
    /// Past this size the log becomes `crash.old.log`, replacing the previous
    /// one, and starts over, so it never grows without bound.
    static constexpr qint64 kRotateAtBytes = 512 * 1024;

    /// `directory` is created on the first record.
    explicit CrashLog(QString directory);

    [[nodiscard]] const QString& path() const noexcept { return path_; }
    [[nodiscard]] const QString& oldPath() const noexcept { return oldPath_; }

    /// Appends one timestamped line. Best-effort: a log that cannot be
    /// written must never take down the app it is recording. Safe to call
    /// from any thread: each line is one write.
    void record(const QString& message) const;

    /// `2026-10-02T16:34:05Z`.
    [[nodiscard]] static QString utcTimestamp(const QDateTime& moment);

private:
    QString directory_;
    QString path_;
    QString oldPath_;
};

}  // namespace halo::core
