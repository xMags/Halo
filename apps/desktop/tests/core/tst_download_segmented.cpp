#include "TestHttpSource.h"
#include "downloads/DownloadEngine.h"
#include "downloads/SegmentTable.h"
#include "downloads/SegmentedRun.h"

#include <QFile>
#include <QFileInfo>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>
#include <optional>
#include <vector>

using namespace halo::core::downloads;
using halo::testing::TestHttpSource;
using Qt::Literals::StringLiterals::operator""_s;
using namespace std::chrono_literals;

namespace {

class MarkerProtector final : public DataProtector {
public:
    std::optional<QByteArray> protect(QByteArrayView plain) const override {
        return QByteArray("SEALED:") + plain.toByteArray();
    }
    std::optional<QByteArray> unprotect(QByteArrayView sealed) const override {
        if (!sealed.startsWith("SEALED:")) {
            return std::nullopt;
        }
        return sealed.sliced(7).toByteArray();
    }
};

QByteArray pattern(qsizetype size) {
    QByteArray bytes(size, 0);
    for (qsizetype index = 0; index < size; ++index) {
        bytes[index] = static_cast<char>((index * 7 + index / 251) % 256);
    }
    return bytes;
}

QByteArray readAll(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

constexpr qsizetype kFileSize = 3'000'000;

}  // namespace

/// Downloads over several connections, against a source that serves ranges.
class DownloadSegmentedTest : public QObject {
    Q_OBJECT

private:
    QTemporaryDir dir_;
    MarkerProtector protector_;
    const QString account_ = u"account-one"_s;

    DownloadEngine::Options options(const QString& name, int connections = 4) {
        DownloadEngine::Options opts;
        opts.dataDir = dir_.filePath(name);
        opts.downloadRoot = dir_.filePath(name + u"-files"_s);
        opts.protector = &protector_;
        opts.account = account_;
        opts.spaceReserve = 1024;
        opts.retryDelayMs = 20;
        opts.durableMs = 50;
        opts.stallMs = 4000;
        opts.firstResponseMs = 4000;
        opts.maxConnections = connections;
        opts.minSplitBytes = 200'000;
        opts.rampInterval = 15ms;
        opts.retryUnit = 5ms;
        return opts;
    }

    static StartRequest request(const QString& url) {
        StartRequest start;
        start.media.videoId = u"tt1"_s;
        start.media.itemId = u"movie:tt1"_s;
        start.media.mediaType = u"movie"_s;
        start.media.title = u"Test Film"_s;
        start.media.filename = u"Test.Film.1080p.mkv"_s;
        start.source.url = url;
        return start;
    }

    static std::optional<Record> startedOf(const StartOutcome& outcome) {
        const auto* started = std::get_if<Started>(&outcome);
        return started != nullptr ? std::optional(started->download) : std::nullopt;
    }

    static bool waitForStatus(DownloadEngine& engine, const QString& jobId, Status status) {
        return QTest::qWaitFor(
            [&] {
                const auto record = engine.find(jobId);
                return record.has_value() && record->status == status;
            },
            15000);
    }

    static void slow(TestHttpSource& source) {
        source.body = pattern(kFileSize);
        source.chunk = 20'000;
        source.tickMs = 4;
    }

    /// Fetches the whole file over one connection after another, never two at
    /// once, and returns the failure it ended with; none when it completed.
    std::optional<Failure> fetchOneAtATime(TestHttpSource& source, const QString& partPath) {
        QFile part(partPath);
        if (!part.open(QIODevice::ReadWrite | QIODevice::Truncate) || !part.resize(kFileSize)) {
            return Failure::Unknown;
        }
        SegmentedConfig config;
        config.url = QUrl(source.url());
        config.validator = QString::fromLatin1(source.etag);
        config.total = kFileSize;
        config.partPath = partPath;
        config.retryUnit = 5ms;
        config.minSplitBytes = kFileSize;
        SegmentedRun run(part, SegmentTable::contiguous(0, kFileSize), config);
        QSignalSpy completed(&run, &SegmentedRun::completed);
        QSignalSpy failed(&run, &SegmentedRun::failed);
        run.start();
        const bool ended =
            QTest::qWaitFor([&] { return !completed.isEmpty() || !failed.isEmpty(); }, 10'000);
        if (!ended) {
            return Failure::Unknown;
        }
        return failed.isEmpty() ? std::nullopt
                                : std::optional(failed.first().first().value<Failure>());
    }

private slots:
    void initTestCase() { QVERIFY(dir_.isValid()); }

    void connectionsThatAnswerButNeverSendEndTheDownload() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(kFileSize);
        // Every answer comes with its headers and then nothing, for good.
        source.silentBodies = true;
        auto opts = options(u"silent"_s, 2);
        opts.stallMs = 300;
        opts.firstResponseMs = 300;
        // The second connection opens half a stall after the first, so one
        // of the two has always just answered when the other times out.
        opts.rampInterval = 150ms;
        DownloadEngine engine(opts);
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(started.has_value());
        // Two connections that each answered must not keep each other going.
        // Each of the engine's attempts lets every segment try a few times
        // first, so this takes several seconds even at these short waits.
        QVERIFY(QTest::qWaitFor(
            [&] {
                const auto record = engine.find(started->jobId);
                return record.has_value() && record->status == Status::Failed;
            },
            45000));
        QCOMPARE(engine.find(started->jobId)->failure, std::optional(Failure::Network));
    }

    void anExtraConnectionTurnedAwayWith404IsALimitNotAnExpiredLink() {
        TestHttpSource source;
        QVERIFY(source.listen());
        slow(source);
        // The whole-file request and the run's first connection are served;
        // the next connection is refused while that one receives.
        source.passFirst = 2;
        source.statuses = {404};
        DownloadEngine engine(options(u"refused-404"_s));
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(started.has_value());
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        QCOMPARE(readAll(engine.find(started->jobId)->target()), source.body);
    }

    void anExtraConnectionTurnedAwayWith403IsALimitNotAnExpiredLink() {
        TestHttpSource source;
        QVERIFY(source.listen());
        slow(source);
        source.passFirst = 2;
        source.statuses = {403, 403};
        DownloadEngine engine(options(u"refused-403"_s));
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(started.has_value());
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        QCOMPARE(readAll(engine.find(started->jobId)->target()), source.body);
    }

    // The refusal of one connection too many can come back before the first
    // connection's own answer does.
    void aRefusalThatOvertakesTheFirstAnswerIsALimitNotAnExpiredLink() {
        TestHttpSource source;
        QVERIFY(source.listen());
        slow(source);
        source.passFirst = 2;
        source.statuses = {403};
        source.heldRequest = 2;
        source.heldMs = 200;
        DownloadEngine engine(options(u"refused-first"_s));
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(started.has_value());
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        QCOMPARE(readAll(engine.find(started->jobId)->target()), source.body);
    }

    // A host can count a connection that has just closed for a moment longer
    // and turn away the one that takes over from it.
    void aLinkThatServedIsAskedAgainWhenItsNextConnectionIsTurnedAway() {
        TestHttpSource source;
        QVERIFY(source.listen());
        slow(source);
        source.dropAfter = 1'000'000;
        source.passFirst = 1;
        source.statuses = {403, 403};
        const QString part = dir_.filePath(u"asked-again.part"_s);
        QCOMPARE(fetchOneAtATime(source, part), std::optional<Failure>());
        QVERIFY(source.statuses.empty());
        QCOMPARE(readAll(part), source.body);
    }

    void aLinkThatExpiresMidwayEndsTheDownloadAsExpired() {
        TestHttpSource source;
        QVERIFY(source.listen());
        slow(source);
        source.dropAfter = 1'000'000;
        source.passFirst = 1;
        source.statuses = std::vector<int>(20, 403);
        QCOMPARE(fetchOneAtATime(source, dir_.filePath(u"expired-midway.part"_s)),
                 std::optional(Failure::SourceExpired));
    }

    void aLinkThatNeverServedIsExpiredAtOnce() {
        TestHttpSource source;
        QVERIFY(source.listen());
        slow(source);
        source.statuses = std::vector<int>(20, 403);
        QCOMPARE(fetchOneAtATime(source, dir_.filePath(u"expired.part"_s)),
                 std::optional(Failure::SourceExpired));
        QCOMPARE(source.seen.size(), std::size_t{1});
    }

    void aBigFileArrivesWholeOverSeveralConnections() {
        TestHttpSource source;
        QVERIFY(source.listen());
        slow(source);
        DownloadEngine engine(options(u"a"_s));
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(started.has_value());
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        const Record done = *engine.find(started->jobId);
        QCOMPARE(readAll(done.target()), source.body);
        QCOMPARE(done.downloadedBytes, quint64(kFileSize));
        QVERIFY2(source.peakLive >= 2, "no second connection was ever open");
        const auto ranged = std::ranges::count_if(
            source.seen, [](const auto& seen) { return seen.range.contains('-'); });
        QVERIFY(ranged >= 2);
        QVERIFY(!QFileInfo::exists(tablePath(done.partPath())));
        QVERIFY(!QFileInfo::exists(done.partPath()));
    }

    // Each connection is one of its own on the wire, as many as the limit,
    // past the six a single network manager opens to one host: a source that
    // limits each connection's speed then serves the file at their sum.
    void everyConnectionIsItsOwnOnTheWire() {
        TestHttpSource source;
        QVERIFY(source.listen());
        slow(source);
        DownloadEngine engine(options(u"lanes"_s, 8));
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(started.has_value());
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        QCOMPARE(readAll(engine.find(started->jobId)->target()), source.body);
        QVERIFY2(source.peakLive > 6, qPrintable(QString::number(source.peakLive)));
        QVERIFY2(source.peakLive <= 8, qPrintable(QString::number(source.peakLive)));
    }

    // segmented.rs: different_bytes_from_two_connections_fail_and_leave_nothing.
    // Where one connection's overlap meets the next segment's head and they
    // disagree, the run stops as invalid range and leaves no part and no
    // table, so the next attempt starts over from the first byte instead of
    // stitching two versions of the file together.
    void differentBytesFromTwoConnectionsFailAndLeaveNothing() {
        TestHttpSource source;
        QVERIFY(source.listen());
        slow(source);
        source.inconsistentRanges = true;
        DownloadEngine engine(options(u"inconsistent"_s));
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(started.has_value());
        QVERIFY(waitForStatus(engine, started->jobId, Status::Failed));
        const Record failed = *engine.find(started->jobId);
        QCOMPARE(failed.failure, std::optional<Failure>(Failure::InvalidRange));
        QVERIFY2(source.peakLive >= 2, "the run never opened a second connection");
        QVERIFY(!QFileInfo::exists(failed.partPath()));
        QVERIFY(!QFileInfo::exists(tablePath(failed.partPath())));
        QVERIFY(!QFileInfo::exists(failed.target()));
    }

    void oneConnectionStaysOneConnection() {
        TestHttpSource source;
        QVERIFY(source.listen());
        slow(source);
        DownloadEngine engine(options(u"b"_s, 1));
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(started.has_value());
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        QCOMPARE(readAll(engine.find(started->jobId)->target()), source.body);
        QCOMPARE(source.peakLive, 1);
    }

    // segmented.rs: a connection that delivered data before it broke is not
    // one failure in a row after another. A host that cuts every connection
    // after a while still finishes the file, however many cuts it takes.
    void aSourceThatKeepsCuttingConnectionsStillFinishes() {
        TestHttpSource source;
        QVERIFY(source.listen());
        slow(source);
        source.dropEvery = 60'000;
        // Fetched in segments, but too few bytes are left after a cut to
        // split a segment, so no fresh segment takes the cut one's place.
        DownloadEngine::Options opts = options(u"cut"_s, 2);
        opts.minSplitBytes = kFileSize / 2;
        DownloadEngine engine(opts);
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(started.has_value());
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        QCOMPARE(readAll(engine.find(started->jobId)->target()), source.body);
        // Far more cuts than one segment's five retries.
        QVERIFY(source.seen.size() > 30);
    }

    void aSourceThatIgnoresRangesFallsBackToOneConnection() {
        TestHttpSource source;
        QVERIFY(source.listen());
        slow(source);
        source.supportRanges = false;
        DownloadEngine engine(options(u"c"_s));
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(started.has_value());
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        const Record done = *engine.find(started->jobId);
        QCOMPARE(readAll(done.target()), source.body);
        QVERIFY(!QFileInfo::exists(tablePath(done.partPath())));
    }

    void aRefusedConnectionIsAskedForAgain() {
        TestHttpSource source;
        QVERIFY(source.listen());
        slow(source);
        // The first request is the whole-file one; the next two are refused.
        source.passFirst = 1;
        source.statuses = {503, 429};
        DownloadEngine engine(options(u"d"_s));
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(started.has_value());
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        QCOMPARE(readAll(engine.find(started->jobId)->target()), source.body);
        QVERIFY(source.statuses.empty());
    }

    // A run whose only connection is told to wait longer than a stall: the
    // wait is the server's, so it is waited out instead of failing as
    // stalled. Too little is left to split, so nothing else opens meanwhile.
    void aServerWaitLongerThanAStallIsWaitedOut() {
        TestHttpSource source;
        QVERIFY(source.listen());
        slow(source);
        source.statuses = {503};
        source.retryAfter = "60";
        constexpr quint64 kDone = kFileSize - 300'000;
        QFile part(dir_.filePath(u"wait.part"_s));
        QVERIFY(part.open(QIODevice::ReadWrite | QIODevice::Truncate));
        QVERIFY(part.write(source.body.left(static_cast<qsizetype>(kDone))) ==
                static_cast<qint64>(kDone));
        QVERIFY(part.resize(kFileSize));
        SegmentedConfig config;
        config.url = QUrl(source.url());
        config.validator = QString::fromLatin1(source.etag);
        config.total = kFileSize;
        config.partPath = part.fileName();
        // A minute's wait is 600 ms here, twice the stall.
        config.stallMs = 300;
        config.retryUnit = 10ms;
        config.maxConnections = 2;
        config.minSplitBytes = 1'000'000;
        config.rampInterval = 15ms;
        SegmentedRun run(part, SegmentTable::contiguous(kDone, kFileSize), config);
        QSignalSpy completed(&run, &SegmentedRun::completed);
        QSignalSpy failed(&run, &SegmentedRun::failed);
        run.start();
        QTRY_VERIFY_WITH_TIMEOUT(!completed.isEmpty() || !failed.isEmpty(), 10'000);
        QVERIFY(failed.isEmpty());
        QVERIFY(source.statuses.empty());
        part.close();
        QCOMPARE(readAll(part.fileName()), source.body);
    }

    void aPausedDownloadResumesPieceByPieceFromItsTable() {
        TestHttpSource source;
        QVERIFY(source.listen());
        slow(source);
        DownloadEngine engine(options(u"e"_s));
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(started.has_value());
        QVERIFY(QTest::qWaitFor(
            [&] { return engine.find(started->jobId)->downloadedBytes > 900'000; }, 15000));
        const QString part = engine.find(started->jobId)->partPath();
        engine.pause(started->jobId);
        QCOMPARE(engine.find(started->jobId)->status, Status::Paused);
        // The part keeps its full length and the table says what arrived.
        QCOMPARE(QFileInfo(part).size(), qint64(kFileSize));
        const auto saved = decodeTable(readAll(tablePath(part)));
        QVERIFY(saved.has_value());
        quint64 saidDone = 0;
        for (const SavedSegment& segment : saved->segments) {
            saidDone += segment.done;
        }
        QVERIFY(saidDone > 0 && saidDone < quint64(kFileSize));
        const auto before = source.seen.size();
        engine.resume(started->jobId);
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        QCOMPARE(readAll(engine.find(started->jobId)->target()), source.body);
        // It asked only for what was missing: no request starts at byte 0.
        for (std::size_t index = before; index < source.seen.size(); ++index) {
            QVERIFY2(!source.seen[index].range.startsWith("bytes=0-"),
                     "a resumed piece was fetched again from the start");
        }
    }

    void aTableThatNoLongerFitsStartsTheFileOver() {
        TestHttpSource source;
        QVERIFY(source.listen());
        slow(source);
        DownloadEngine engine(options(u"f"_s));
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(started.has_value());
        QVERIFY(QTest::qWaitFor(
            [&] { return engine.find(started->jobId)->downloadedBytes > 600'000; }, 15000));
        const QString part = engine.find(started->jobId)->partPath();
        engine.pause(started->jobId);
        QFile table(tablePath(part));
        QVERIFY(table.open(QIODevice::WriteOnly | QIODevice::Truncate));
        table.write("{ not a table");
        table.close();
        engine.resume(started->jobId);
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        QCOMPARE(readAll(engine.find(started->jobId)->target()), source.body);
    }

    void removingADownloadRemovesItsTable() {
        TestHttpSource source;
        QVERIFY(source.listen());
        slow(source);
        DownloadEngine engine(options(u"g"_s));
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(started.has_value());
        QVERIFY(QTest::qWaitFor(
            [&] { return engine.find(started->jobId)->downloadedBytes > 500'000; }, 15000));
        const QString part = engine.find(started->jobId)->partPath();
        engine.pause(started->jobId);
        QVERIFY(QFileInfo::exists(tablePath(part)));
        engine.remove(started->jobId);
        QTRY_VERIFY_WITH_TIMEOUT(!QFileInfo::exists(tablePath(part)), 5000);
        QVERIFY(!QFileInfo::exists(part));
    }
};

QTEST_MAIN(DownloadSegmentedTest)
#include "tst_download_segmented.moc"
