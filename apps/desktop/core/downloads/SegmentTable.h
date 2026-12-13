#pragma once

#include "downloads/SegmentPlan.h"

#include <QByteArray>
#include <QByteArrayView>
#include <QList>
#include <QString>

#include <chrono>
#include <optional>

namespace halo::core::downloads {

/// Bytes a connection reads past its segment's end, compared with what the
/// next segment's own connection received there.
inline constexpr qsizetype kOverlapBytes = 64;

struct Segment {
    quint32 key = 0;
    quint64 start = 0;
    /// Exclusive; `kUnboundedEnd` while the file's size is unknown.
    quint64 end = 0;
    /// The next byte to receive; everything before it is written.
    quint64 position = 0;
    std::optional<quint64> connection;
    std::optional<ConnectionBudget::Clock::time_point> retryAt;
    int attempts = 0;
    /// The first bytes of the segment as its own connection received them.
    QByteArray head;
    bool headFromStart = false;
    /// Bytes the previous segment's connection read past its end, not yet all
    /// compared with `head`.
    QByteArray overlapFromPrevious;

    [[nodiscard]] bool isComplete() const noexcept {
        return end != kUnboundedEnd && position >= end;
    }
};

/// One saved segment: `done` counts the bytes from `start` that were on disk,
/// synced, when the table was written.
struct SavedSegment {
    quint64 start = 0;
    quint64 end = 0;
    quint64 done = 0;
};

struct SavedTable {
    int version = 1;
    quint64 total = 0;
    QString validator;
    QList<SavedSegment> segments;
};

/// The sidecar's bytes, and the table they describe (nothing for bytes that
/// are not a table: the sidecar is a file anyone can edit).
[[nodiscard]] QByteArray encodeTable(const SavedTable& table);
[[nodiscard]] std::optional<SavedTable> decodeTable(const QByteArray& raw);
/// The sidecar beside a part file, and where it is written before it
/// replaces the old one.
[[nodiscard]] QString tablePath(const QString& partPath);
[[nodiscard]] QString tableTempPath(const QString& tablePath);

/// The segments of one download, in file order and contiguous from 0 to the
/// end of the file: which byte ranges exist, how far each has arrived, which
/// connection serves it. Bookkeeping only, with no network and no disk.
class SegmentTable {
public:
    using Clock = ConnectionBudget::Clock;

    /// The table of a part written front to back: `done` bytes received, the
    /// rest one segment up to `end`.
    [[nodiscard]] static SegmentTable contiguous(quint64 done, quint64 end);

    /// The table a sidecar describes, when it still describes this download:
    /// same size, same validator, segments that cover the file exactly, and
    /// no claim to bytes past the end of the part on disk. Neighbours behind a
    /// finished segment are folded into it so tables do not grow from run to
    /// run.
    [[nodiscard]] static std::optional<SegmentTable> restore(const SavedTable& saved, quint64 total,
                                                             const QString& validator,
                                                             quint64 partLength);

    /// The table as it stands, for the sidecar. The caller writes it only
    /// after syncing the part, so every `done` byte is on disk.
    [[nodiscard]] SavedTable saved(quint64 total, const QString& validator) const;

    [[nodiscard]] const QList<Segment>& segments() const noexcept { return segments_; }
    [[nodiscard]] const Segment* get(quint32 key) const;
    [[nodiscard]] Segment* get(quint32 key);
    /// The segment that starts where `key` ends, and the one that ends where
    /// it starts.
    [[nodiscard]] const Segment* nextOf(quint32 key) const;
    [[nodiscard]] const Segment* previousOf(quint32 key) const;

    /// Work for one free connection, with segments that wait to be retried
    /// counted as taken. Nothing while the file's size is unknown.
    [[nodiscard]] std::optional<PlanStep> choose(Clock::time_point now,
                                                 quint64 minSplitBytes = kMinSplitBytes) const;
    /// The key of the segment a step serves, splitting first when it says so.
    [[nodiscard]] std::optional<quint32> takeStep(const PlanStep& step);

    /// Gives the segment after `key` back to it, when no connection serves
    /// that one and nothing of it arrived yet.
    bool absorbNext(quint32 key);

    /// `connection` starts serving `key` from its position. Starting at the
    /// segment's first byte, it records the head the overlap check needs.
    void begin(quint32 key, quint64 connection);
    /// The connection serving `key` stopped.
    void release(quint32 key);
    /// `bytes` were written at `key`'s position. False when they contradict
    /// what a neighbouring connection read for the same offsets.
    [[nodiscard]] bool record(quint32 key, QByteArrayView bytes);

    /// How many bytes past its end the connection serving `key` should read
    /// for the overlap check: none when no next segment can still be compared.
    [[nodiscard]] qsizetype overlapWanted(quint32 key, quint64 total) const;
    /// Hands the bytes read past `key`'s end to the next segment, comparing
    /// what its own connection already received. False on a mismatch.
    [[nodiscard]] bool handOverOverlap(quint32 key, const QByteArray& overlap);

    /// Bytes written across every segment.
    [[nodiscard]] quint64 received() const;
    [[nodiscard]] bool isComplete() const;
    /// The earliest moment a waiting segment may be asked for again.
    [[nodiscard]] std::optional<Clock::time_point> nextRetry(Clock::time_point now) const;

private:
    [[nodiscard]] qsizetype indexOf(quint32 key) const;
    void push(quint64 start, quint64 end, quint64 position);
    [[nodiscard]] std::optional<quint32> split(qsizetype index, quint64 at);
    [[nodiscard]] static bool verifyOverlap(Segment& segment);

    QList<Segment> segments_;
    quint32 nextKey_ = 0;
};

}  // namespace halo::core::downloads
