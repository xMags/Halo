#pragma once

#include <QList>
#include <QString>

namespace halo::core {

/// One chapter of a video, as the file names it.
struct Chapter {
    /// Where it starts, in seconds.
    double start = 0.0;
    QString title;

    friend bool operator==(const Chapter&, const Chapter&) = default;
};

/// The chapters worth showing on a seek bar, from what the file says: in
/// order of time, each at a real moment before the end (`duration`, when
/// known), none within a second of the one before, and each named
/// ("Chapter 3" when the file gives no name). None at all when fewer than
/// two are left, since one chapter marks nothing.
[[nodiscard]] QList<Chapter> usableChapters(QList<Chapter> chapters, double duration);

/// The index of the chapter playing at `seconds`, or -1 before the first.
[[nodiscard]] qsizetype chapterAt(const QList<Chapter>& chapters, double seconds);

}  // namespace halo::core
