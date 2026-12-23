#include "downloads/SegmentedRun.h"

#include "downloads/FileSync.h"
#include "downloads/HttpAnswer.h"
#include "downloads/Redirect.h"

#include <QFileInfo>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QStorageInfo>

#include <algorithm>
#include <limits>

using namespace std::chrono_literals;

namespace halo::core::downloads {

namespace {

/// How often one segment is asked for again, with no other connection
/// receiving, before the run gives up.
constexpr int kSegmentAttempts = 5;
constexpr qint64 kProgressMs = 250;

std::optional<quint64> retryAfterSeconds(const QNetworkReply& reply) {
    bool ok = false;
    const quint64 seconds = reply.rawHeader("Retry-After").trimmed().toULongLong(&ok);
    return ok ? std::optional(seconds) : std::nullopt;
}

}  // namespace

SegmentedRun::SegmentedRun(QFile& part, SegmentTable table, SegmentedConfig config,
                           QObject* parent)
    : QObject(parent),
      part_(part),
      table_(std::move(table)),
      config_(std::move(config)),
      space_(QFileInfo(config_.partPath).absolutePath(), config_.spaceReserve,
             config_.spaceCheckMs),
      budget_(config_.maxConnections, config_.rampInterval, ConnectionBudget::Clock::now()) {
    stall_.setSingleShot(true);
    connect(&stall_, &QTimer::timeout, this, [this] { fail(Failure::Network); });
    scheduleTimer_.setSingleShot(true);
    connect(&scheduleTimer_, &QTimer::timeout, this, &SegmentedRun::schedule);
    sidecarTimer_.setInterval(config_.sidecarMs);
    connect(&sidecarTimer_, &QTimer::timeout, this, &SegmentedRun::saveTable);
}

SegmentedRun::~SegmentedRun() {
    stopAll();
}

std::optional<quint64> SegmentedRun::contiguousBytes() const {
    const QList<Segment>& segments = table_.segments();
    if (segments.isEmpty()) {
        return std::nullopt;
    }
    for (qsizetype index = 1; index < segments.size(); ++index) {
        if (segments.at(index).position != segments.at(index).start) {
            return std::nullopt;
        }
    }
    return segments.first().position - segments.first().start;
}

void SegmentedRun::start() {
    clock_.start();
    stall_.start(config_.stallMs);
    sidecarTimer_.start();
    // A crash right after this point resumes from the table, not from the length.
    saveTable();
    schedule();
}

void SegmentedRun::stop() {
    if (ended_) {
        return;
    }
    ended_ = true;
    stopAll();
    saveTable();
}

void SegmentedRun::stopAll() {
    stall_.stop();
    scheduleTimer_.stop();
    sidecarTimer_.stop();
    QList<QPointer<QNetworkReply>> replies;
    for (const auto& [id, connection] : connections_) {
        replies.append(connection->reply);
        table_.release(connection->key);
    }
    // Gone from the map first, so the replies' own `finished` finds nothing.
    connections_.clear();
    for (const QPointer<QNetworkReply>& reply : replies) {
        if (reply) {
            reply->abort();
            reply->deleteLater();
        }
    }
}

SegmentedRun::Connection* SegmentedRun::find(quint64 id, const QNetworkReply* reply) {
    const auto found = connections_.find(id);
    if (found == connections_.end() || found->second->reply.data() != reply) {
        return nullptr;
    }
    return found->second.get();
}

bool SegmentedRun::mayBeConnectionLimit(const Connection& connection) const {
    // Another connection still waiting for its answer counts as well: the
    // refusal of one too many can arrive before the first one's answer.
    if (connections_.size() > 1) {
        return true;
    }
    // On its own, on a link that has served this run: the host may still count
    // a connection that has just closed. An expired link keeps refusing.
    const Segment* const segment = table_.get(connection.key);
    return rangesProven_ && segment != nullptr && segment->attempts < kSegmentAttempts;
}

int SegmentedRun::receivingCount(quint64 except) const {
    int count = 0;
    for (const auto& [id, connection] : connections_) {
        if (connection->id != except && connection->headersOk && connection->receivedData) {
            ++count;
        }
    }
    return count;
}

std::size_t SegmentedRun::freeLane() {
    std::vector<bool> used(lanes_.size(), false);
    for (const auto& [id, connection] : connections_) {
        if (connection->lane < used.size()) {
            used[connection->lane] = true;
        }
    }
    for (std::size_t lane = 0; lane < used.size(); ++lane) {
        if (!used[lane]) {
            return lane;
        }
    }
    lanes_.push_back(std::make_unique<QNetworkAccessManager>());
    return lanes_.size() - 1;
}

void SegmentedRun::open(quint32 key) {
    auto connection = std::make_unique<Connection>();
    connection->id = nextId_++;
    connection->key = key;
    connection->url = config_.url;
    connection->wanted = table_.overlapWanted(key, config_.total);
    connection->lane = freeLane();
    connection->idle = std::make_unique<QTimer>();
    connection->idle->setSingleShot(true);
    const quint64 id = connection->id;
    connect(connection->idle.get(), &QTimer::timeout, this, [this, id] {
        const auto found = connections_.find(id);
        if (found != connections_.end()) {
            retryLater(*found->second, std::nullopt, false);
        }
    });
    table_.begin(key, id);
    if (const Segment* segment = table_.get(key)) {
        connection->startedAt = segment->position;
    }
    Connection& stored = *connection;
    connections_.emplace(id, std::move(connection));
    peak_ = std::max(peak_, static_cast<int>(connections_.size()));
    send(stored);
}

void SegmentedRun::send(Connection& connection) {
    const Segment* segment = table_.get(connection.key);
    if (segment == nullptr) {
        return;
    }
    QNetworkRequest request(connection.url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::AutoDeleteReplyOnFinishAttribute, false);
    // Bytes exactly as stored: no transfer compression to mix into a ranged answer.
    request.setRawHeader("Accept-Encoding", "identity");
    if (!connection.crossOrigin) {
        for (const auto& [name, value] : config_.headers) {
            if (!ownedByTransfer(name)) {
                request.setRawHeader(name, value);
            }
        }
    }
    // A little past the segment's end, for the overlap check.
    const quint64 last =
        std::min(config_.total - 1, segment->end - 1 + static_cast<quint64>(connection.wanted));
    request.setRawHeader(
        "Range", "bytes=" + QByteArray::number(segment->position) + "-" + QByteArray::number(last));
    if (!config_.validator.isEmpty()) {
        request.setRawHeader("If-Range", config_.validator.toLatin1());
    }
    connection.headersSeen = false;
    connection.headersOk = false;
    connection.superseded = false;
    QNetworkReply* const reply = lanes_.at(connection.lane)->get(request);
    connection.reply = reply;
    connection.idle->start(config_.stallMs);
    const quint64 id = connection.id;
    connect(reply, &QNetworkReply::metaDataChanged, this, [this, id, reply] {
        Connection* const current = find(id, reply);
        if (current != nullptr && !current->headersSeen) {
            onHeaders(*current);
        }
    });
    connect(reply, &QNetworkReply::readyRead, this, [this, id, reply] {
        if (Connection* const current = find(id, reply)) {
            onData(*current);
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, id, reply] {
        if (Connection* const current = find(id, reply)) {
            onFinished(*current);
        }
        reply->deleteLater();
    });
}

void SegmentedRun::onHeaders(Connection& connection) {
    QNetworkReply* const reply = connection.reply;
    const QVariant statusValue = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
    if (!statusValue.isValid()) {
        return;
    }
    connection.headersSeen = true;
    const int status = statusValue.toInt();

    if (isRedirectStatus(status)) {
        const auto target = nextRedirectTarget(
            connection.url, QString::fromUtf8(reply->rawHeader("Location")), connection.hops);
        if (!target) {
            fail(Failure::SourceRejected);
            return;
        }
        connection.crossOrigin = connection.crossOrigin || !target->sameOrigin;
        connection.url = target->url;
        ++connection.hops;
        // The old reply no longer matches the connection, so its `finished` is ignored.
        connection.reply.clear();
        reply->abort();
        reply->deleteLater();
        send(connection);
        return;
    }
    const Classified verdict = classify(status);
    // Some hosts turn away one connection too many with 403 or 404.
    if (verdict.verdict == Verdict::Permanent && (status == 403 || status == 404) &&
        mayBeConnectionLimit(connection)) {
        retryLater(connection, retryAfterSeconds(*reply), true);
        return;
    }
    if (verdict.verdict == Verdict::Permanent) {
        fail(verdict.failure);
        return;
    }
    if (verdict.verdict == Verdict::Retryable) {
        retryLater(connection, retryAfterSeconds(*reply), true);
        return;
    }
    if (status == 200) {
        if (!rangesProven_) {
            ended_ = true;
            stopAll();
            emit rangesUnsupported();
            return;
        }
        // A source that served ranges and now sends the whole file changed under us.
        retryLater(connection, std::nullopt, true);
        return;
    }
    const Segment* segment = table_.get(connection.key);
    const auto range = parseContentRange(QString::fromLatin1(reply->rawHeader("Content-Range")));
    // Every connection must continue the same object exactly where it asked.
    if (segment == nullptr ||
        !continuesObject(range, reply->rawHeader("Content-Length"),
                         validatorOf(reply->rawHeader("ETag"), reply->rawHeader("Last-Modified")),
                         {segment->position, config_.total, config_.validator})) {
        fail(Failure::InvalidRange);
        return;
    }
    rangesProven_ = true;
    connection.headersOk = true;
    connection.idle->start(config_.stallMs);
    stall_.start(config_.stallMs);
    onData(connection);
}

void SegmentedRun::onData(Connection& connection) {
    if (!connection.headersOk || !connection.reply) {
        return;
    }
    const QByteArray chunk = connection.reply->readAll();
    if (chunk.isEmpty()) {
        return;
    }
    connection.receivedData = true;
    connection.idle->start(config_.stallMs);
    stall_.start(config_.stallMs);

    Segment* segment = table_.get(connection.key);
    if (segment == nullptr) {
        return;
    }
    const quint64 room = segment->end > segment->position ? segment->end - segment->position : 0;
    const qsizetype inside = static_cast<qsizetype>(std::min<quint64>(chunk.size(), room));
    if (inside > 0) {
        const auto size = static_cast<quint64>(inside);
        if (!space_.admit(size,
                          spaceNeeded(config_.preallocated, size, table_.received(), config_.total,
                                      std::nullopt),
                          clock_.elapsed())) {
            fail(Failure::StorageFull);
            return;
        }
        if (!part_.seek(static_cast<qint64>(segment->position)) ||
            part_.write(chunk.constData(), inside) != inside) {
            const QStorageInfo storage(QFileInfo(config_.partPath).absolutePath());
            fail(storage.isValid() && storage.bytesAvailable() < static_cast<qint64>(inside)
                     ? Failure::StorageFull
                     : Failure::Unknown);
            return;
        }
        if (!table_.record(connection.key, QByteArrayView(chunk.constData(), inside))) {
            failCorrupt();
            return;
        }
    }
    if (chunk.size() > inside && connection.overlap.size() < connection.wanted) {
        connection.overlap.append(chunk.mid(inside, connection.wanted - connection.overlap.size()));
    }
    if (segment->isComplete() && connection.overlap.size() >= connection.wanted) {
        finishSegment(connection);
        return;
    }
    noteProgress(false);
}

void SegmentedRun::onFinished(Connection& connection) {
    const quint64 id = connection.id;
    QNetworkReply* const reply = connection.reply;
    const bool failedOnTheWire = reply->error() != QNetworkReply::NoError;
    onData(connection);
    // `onData` may have ended this connection or the whole run.
    const auto found = connections_.find(id);
    if (ended_ || found == connections_.end()) {
        return;
    }
    Connection& current = *found->second;
    const Segment* segment = table_.get(current.key);
    if (segment != nullptr && segment->isComplete()) {
        finishSegment(current);
        return;
    }
    static_cast<void>(failedOnTheWire);
    retryLater(current, std::nullopt, false);
}

void SegmentedRun::finishSegment(Connection& connection) {
    const quint32 key = connection.key;
    const bool matches =
        connection.overlap.isEmpty() || table_.handOverOverlap(key, connection.overlap);
    if (!matches) {
        failCorrupt();
        return;
    }
    drop(connection);
    noteProgress(true);
    schedule();
}

void SegmentedRun::retryLater(Connection& connection, std::optional<quint64> retryAfter,
                              bool refused) {
    if (refused) {
        budget_.refuse(receivingCount(connection.id));
    }
    if (Segment* segment = table_.get(connection.key)) {
        // Data arrived on this connection first: not one failure in a row
        // after another, so a host that keeps cutting long transfers still
        // finishes the file.
        if (segment->position > connection.startedAt) {
            segment->attempts = 0;
        }
        ++segment->attempts;
        // While other connections still receive, the segment waits its turn
        // again; only a connection left on its own gives up. Receiving means
        // bytes arrived: connections that answer and then send nothing must
        // not keep each other going forever.
        if (segment->attempts > kSegmentAttempts && receivingCount(connection.id) == 0) {
            fail(refused ? Failure::ServerUnavailable : Failure::Network);
            return;
        }
        segment->retryAt =
            Clock::now() + retryDelay(segment->attempts, retryAfter).count() * config_.retryUnit;
    }
    drop(connection);
    schedule();
}

void SegmentedRun::drop(Connection& connection) {
    const quint64 id = connection.id;
    const QPointer<QNetworkReply> reply = connection.reply;
    table_.release(connection.key);
    // `connection` is gone after this.
    connections_.erase(id);
    if (reply) {
        reply->abort();
        reply->deleteLater();
    }
}

void SegmentedRun::schedule() {
    if (ended_) {
        return;
    }
    const auto now = Clock::now();
    budget_.ramp(now);
    if (table_.isComplete()) {
        if (connections_.empty()) {
            finalize();
        }
        return;
    }
    while (static_cast<int>(connections_.size()) < budget_.allowed()) {
        const auto step = table_.choose(now, config_.minSplitBytes);
        if (!step.has_value()) {
            break;
        }
        // A split segment's connection now has a neighbour to compare with.
        std::optional<quint32> splitKey;
        if (const auto* split = std::get_if<SplitSegment>(&*step)) {
            splitKey = table_.segments().at(split->index).key;
        }
        const auto key = table_.takeStep(*step);
        if (!key.has_value()) {
            break;
        }
        if (splitKey.has_value()) {
            for (const auto& [id, connection] : connections_) {
                if (connection->key == *splitKey) {
                    connection->wanted = table_.overlapWanted(*splitKey, config_.total);
                }
            }
        }
        open(*key);
        if (ended_) {
            return;
        }
    }
    std::optional<Clock::time_point> next = budget_.nextRamp();
    if (const auto retry = table_.nextRetry(now);
        retry.has_value() && (!next.has_value() || *retry < *next)) {
        next = retry;
    }
    if (next.has_value()) {
        const std::chrono::milliseconds wait = std::max<std::chrono::milliseconds>(
            1ms, std::chrono::ceil<std::chrono::milliseconds>(*next - now));
        scheduleTimer_.start(wait);
        // Nothing open: every connection is waiting out the server's own
        // wait (a Retry-After of up to a minute, longer than the stall).
        // That is not a stall, so the stall is counted from the wait's end.
        if (connections_.empty()) {
            stall_.start(static_cast<int>(
                std::min<qint64>(std::numeric_limits<int>::max(),
                                 static_cast<qint64>(config_.stallMs) + wait.count())));
        }
    } else {
        scheduleTimer_.stop();
    }
}

void SegmentedRun::noteProgress(bool force) {
    const qint64 now = clock_.elapsed();
    if (!force && lastProgress_ >= 0 && now - lastProgress_ < kProgressMs) {
        return;
    }
    lastProgress_ = now;
    emit progress(table_.received());
}

void SegmentedRun::saveTable() {
    if (!syncFile(part_)) {
        return;
    }
    QSaveFile out(tablePath(config_.partPath));
    if (!out.open(QIODevice::WriteOnly)) {
        return;
    }
    out.write(encodeTable(table_.saved(config_.total, config_.validator)));
    static_cast<void>(out.commit());
}

void SegmentedRun::finalize() {
    // The last buffered bytes reach the disk before the table that vouches
    // for them goes. When they cannot (a drive removed, a disk full), the
    // run fails and the table from the last save stays, so a retry fetches
    // again what never landed instead of keeping zeros.
    if (!syncFile(part_)) {
        const QStorageInfo storage(QFileInfo(config_.partPath).absolutePath());
        fail(storage.isValid() && storage.bytesAvailable() <= 0 ? Failure::StorageFull
                                                                : Failure::Unknown);
        return;
    }
    ended_ = true;
    stall_.stop();
    scheduleTimer_.stop();
    sidecarTimer_.stop();
    const QString table = tablePath(config_.partPath);
    QFile::remove(table);
    QFile::remove(tableTempPath(table));
    emit progress(table_.received());
    emit completed();
}

void SegmentedRun::failCorrupt() {
    if (ended_) {
        return;
    }
    ended_ = true;
    stopAll();
    // Two connections disagreed about the same bytes: nothing on disk can be
    // trusted. The part goes first, so a full-length part never outlives its
    // table; the table only once the part is gone.
    part_.close();
    if (QFile::remove(config_.partPath)) {
        const QString table = tablePath(config_.partPath);
        QFile::remove(table);
        QFile::remove(tableTempPath(table));
    }
    emit failed(Failure::InvalidRange);
}

void SegmentedRun::fail(Failure failure) {
    if (ended_) {
        return;
    }
    ended_ = true;
    stopAll();
    saveTable();
    emit failed(failure);
}

}  // namespace halo::core::downloads
