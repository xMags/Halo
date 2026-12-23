#pragma once

#include "downloads/DownloadTypes.h"
#include "downloads/SegmentTable.h"
#include "downloads/SpaceWatch.h"

#include <QByteArray>
#include <QElapsedTimer>
#include <QFile>
#include <QHash>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPair>
#include <QPointer>
#include <QTimer>
#include <QUrl>

#include <chrono>
#include <cstddef>
#include <map>
#include <memory>
#include <vector>

class QNetworkReply;

namespace halo::core::downloads {

struct SegmentedConfig {
    /// Where the bytes are, after any redirects the first connection followed.
    QUrl url;
    /// Sent with every request that stays on the source's origin.
    QList<QPair<QByteArray, QByteArray>> headers;
    /// The strong validator the first answer gave; each request carries it as
    /// `If-Range`, so a source that changed answers 200 and is noticed.
    QString validator;
    quint64 total = 0;
    QString partPath;
    int stallMs = 45'000;
    int maxConnections = kMaxConnections;
    quint64 minSplitBytes = kMinSplitBytes;
    std::chrono::milliseconds rampInterval = kRampInterval;
    /// What one second of `retryDelay` is worth; tests shorten it.
    std::chrono::milliseconds retryUnit{1000};
    int sidecarMs = 2'000;
    /// Free space that must remain on the volume, and how often it is
    /// looked at while bytes arrive.
    quint64 spaceReserve = 64ULL * 1024 * 1024;
    int spaceCheckMs = 250;
    /// The part already holds its whole length on the volume (not sparse),
    /// so a write inside it needs no more room.
    bool preallocated = false;
};

/// Fetches one file over several HTTP connections, each serving a byte range
/// of it, and writes every byte at its own offset in `part`. The engine's
/// thread only: it reads replies on it.
///
/// Each connection goes out through a network manager of its own (a lane),
/// so each is a connection of its own on the wire: one manager would send
/// them all down one HTTP/2 connection, or at most six HTTP/1.1 ones to a
/// host, and a source that limits each connection's speed (as debrid CDNs
/// do) would then serve the whole file at one connection's speed.
///
/// One connection starts; another joins every ramp interval up to the limit,
/// each taking the idle segment with the most left or halving the busiest.
/// A refusal while others still receive fixes the run's ceiling. The table is
/// saved beside the part, only after the part is synced, so a later run
/// resumes each segment and never trusts a byte that was not on disk. Every
/// connection reads a little past its segment's end, and those bytes must
/// match what the next segment's connection received, or the source served
/// two different objects.
class SegmentedRun : public QObject {
    Q_OBJECT

public:
    using Clock = ConnectionBudget::Clock;

    /// `part` outlives the run and is open for writing.
    SegmentedRun(QFile& part, SegmentTable table, SegmentedConfig config,
                 QObject* parent = nullptr);
    ~SegmentedRun() override;

    void start();
    /// Stops every connection, syncs the part and saves the table. Silent.
    void stop();

    [[nodiscard]] quint64 received() const { return table_.received(); }
    [[nodiscard]] int connections() const { return static_cast<int>(connections_.size()); }
    /// The bytes received when they all form the start of the file (nothing
    /// was written past a gap), otherwise nothing.
    [[nodiscard]] std::optional<quint64> contiguousBytes() const;
    /// The most connections that were open at once.
    [[nodiscard]] int peakConnections() const noexcept { return peak_; }

signals:
    void progress(quint64 received);
    /// Every byte is in; the part is synced and the table file is gone.
    void completed();
    void failed(halo::core::downloads::Failure failure);
    /// The first answer ignored the range request. Nothing was written, and
    /// the run is stopped: the caller carries on with one connection.
    void rangesUnsupported();

private:
    struct Connection {
        quint64 id = 0;
        quint32 key = 0;
        QUrl url;
        bool crossOrigin = false;
        int hops = 0;
        QPointer<QNetworkReply> reply;
        qsizetype wanted = 0;
        QByteArray overlap;
        bool headersOk = false;
        bool headersSeen = false;
        bool superseded = false;
        bool receivedData = false;
        /// The segment's position when this connection opened.
        quint64 startedAt = 0;
        /// The lane it goes out through, kept across redirects.
        std::size_t lane = 0;
        std::unique_ptr<QTimer> idle;
    };

    Connection* find(quint64 id, const QNetworkReply* reply);
    void open(quint32 key);
    void send(Connection& connection);
    void onHeaders(Connection& connection);
    void onData(Connection& connection);
    void onFinished(Connection& connection);
    void finishSegment(Connection& connection);
    /// A connection ended before its segment did: ask for the rest later.
    void retryLater(Connection& connection, std::optional<quint64> retryAfter, bool refused);
    void drop(Connection& connection);
    void schedule();
    void saveTable();
    void finalize();
    /// Ends the run as invalid range after a content mismatch, leaving no
    /// part and no table behind (`abandon` of a corrupt run in segmented.rs).
    void failCorrupt();
    void fail(Failure failure);
    void stopAll();
    void noteProgress(bool force);
    [[nodiscard]] int receivingCount(quint64 except) const;
    /// Whether a refusal may mean one connection too many, not an expired link.
    [[nodiscard]] bool mayBeConnectionLimit(const Connection& connection) const;
    /// A lane no open connection uses, made when every one is in use.
    [[nodiscard]] std::size_t freeLane();

    QFile& part_;
    SegmentTable table_;
    SegmentedConfig config_;
    SpaceWatch space_;
    ConnectionBudget budget_;
    std::map<quint64, std::unique_ptr<Connection>> connections_;
    quint64 nextId_ = 1;
    int peak_ = 0;
    bool rangesProven_ = false;
    bool ended_ = false;
    QTimer stall_;
    QTimer scheduleTimer_;
    QTimer sidecarTimer_;
    QElapsedTimer clock_;
    qint64 lastProgress_ = -1;
    /// One network manager per connection that has been open at once.
    /// Declared last, so it goes first: its replies are deleted before the
    /// rest of the run.
    std::vector<std::unique_ptr<QNetworkAccessManager>> lanes_;
};

}  // namespace halo::core::downloads
