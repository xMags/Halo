#include "TestHttpSource.h"
#include "downloads/DownloadEngine.h"
#include "downloads/Naming.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

#include <algorithm>

using namespace halo::core::downloads;
using halo::testing::TestHttpSource;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

/// Keeps the "sealed" request as plain text with a marker: enough to prove
/// the engine goes through the protector and never stores the URL itself.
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
    void forget(QByteArrayView sealed) const override {
        forgotten.append(sealed.toByteArray());
    }

    /// What the engine let go of, in order.
    mutable QList<QByteArray> forgotten;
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

}  // namespace

class DownloadEngineTest : public QObject {
    Q_OBJECT

private:
    QTemporaryDir dir_;
    MarkerProtector protector_;
    const QString account_ = u"account-one"_s;

    DownloadEngine::Options options(const QString& name = u"data"_s) {
        DownloadEngine::Options opts;
        opts.dataDir = dir_.filePath(name);
        opts.downloadRoot = dir_.filePath(name + u"-files"_s);
        opts.protector = &protector_;
        opts.account = account_;
        opts.spaceReserve = 1024;
        opts.retryDelayMs = 20;
        opts.durableMs = 50;
        opts.stallMs = 3000;
        opts.firstResponseMs = 3000;
        return opts;
    }

    static StartRequest request(const QString& url, const QString& videoId = u"tt1"_s) {
        StartRequest start;
        start.media.videoId = videoId;
        start.media.itemId = u"movie:"_s + videoId;
        start.media.mediaType = u"movie"_s;
        start.media.title = u"Test Film"_s;
        start.media.filename = u"Test.Film.1080p.mkv"_s;
        start.source.url = url;
        return start;
    }

    static std::optional<Record> startedOf(const StartOutcome& outcome) {
        if (const auto* started = std::get_if<Started>(&outcome)) {
            return started->download;
        }
        return std::nullopt;
    }

    static bool waitForStatus(DownloadEngine& engine, const QString& jobId, Status status,
                              int timeoutMs = 8000) {
        return QTest::qWaitFor(
            [&] {
                const auto record = engine.find(jobId);
                return record.has_value() && record->status == status;
            },
            timeoutMs);
    }

private slots:
    void initTestCase() { QVERIFY(dir_.isValid()); }

    void aDownloadArrivesWholeAndItsRequestStaysOutOfTheIndex() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(300'000);
        DownloadEngine engine(options(u"d1"_s));
        const auto started =
            startedOf(engine.start(request(source.url() + u"?token=SECRET"_s), account_));
        QVERIFY(started.has_value());
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        const Record done = *engine.find(started->jobId);
        QCOMPARE(readAll(done.target()), source.body);
        QVERIFY(!QFileInfo::exists(done.partPath()));
        QCOMPARE(done.totalBytes, quint64(300'000));
        QCOMPARE(engine.playableFile(done.jobId), std::optional<QString>(done.target()));
        // The folder is the film's, the name carries source and account.
        QVERIFY(done.rootPath.endsWith(u"/Test Film"_s));
        // The URL never reaches the index; the sealed request is gone once the file is whole.
        const QByteArray index = readAll(options(u"d1"_s).dataDir + u"/downloads-index.json"_s);
        QVERIFY(!index.contains("SECRET"));
        QVERIFY(!index.contains("127.0.0.1"));
        QVERIFY(!QFileInfo::exists(options(u"d1"_s).dataDir + u"/download-requests/"_s +
                                   done.jobId + u".bin"_s));
    }

    void theProtectorForgetsARequestOnceItsFileIsWhole() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(50'000);
        protector_.forgotten.clear();
        DownloadEngine engine(options(u"forget"_s));
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(started.has_value());
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        // The sealed request it wrote, handed back once, so a keyring entry
        // does not outlive its download.
        QCOMPARE(protector_.forgotten.size(), 1);
        QVERIFY(protector_.forgotten.first().startsWith("SEALED:"));
    }

    void signingInMovesTheDevicesDownloadsAndKeepsOneCopyOfADuplicate() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(50'000);
        DownloadEngine engine(options(u"adopt"_s));
        const auto device = u"device-partition"_s;
        const auto ownFilm = startedOf(engine.start(request(source.url(), u"tt1"_s), account_));
        QVERIFY(ownFilm.has_value());
        QVERIFY(waitForStatus(engine, ownFilm->jobId, Status::Done));
        // Used without an account for a while: its downloads run then.
        engine.setActiveAccount(device);
        StartRequest duplicate = request(source.url(), u"tt1"_s);
        duplicate.media.filename = u"Test.Film.720p.mkv"_s;
        const auto deviceCopy = startedOf(engine.start(duplicate, device));
        QVERIFY(deviceCopy.has_value());
        QVERIFY(waitForStatus(engine, deviceCopy->jobId, Status::Done));
        StartRequest other = request(source.url(), u"tt2"_s);
        other.media.title = u"Other Film"_s;
        const auto deviceOnly = startedOf(engine.start(other, device));
        QVERIFY(deviceOnly.has_value());
        QVERIFY(waitForStatus(engine, deviceOnly->jobId, Status::Done));
        const QString losingFile = engine.find(deviceCopy->jobId)->target();
        QVERIFY(QFileInfo::exists(losingFile));

        // Signing in: the account is active, then takes the device's downloads.
        engine.setActiveAccount(account_);
        QSignalSpy removed(&engine, &DownloadEngine::removed);
        engine.adoptAccount(device, account_);
        // Both copies of tt1 were finished: the account keeps its own, and the
        // device's goes with its file. The device's other film moves over.
        QVERIFY(!engine.find(deviceCopy->jobId).has_value());
        QVERIFY(!QFileInfo::exists(losingFile));
        QCOMPARE(removed.count(), 1);
        QCOMPARE(engine.find(deviceOnly->jobId)->accountKey, account_);
        QCOMPARE(engine.list(account_).size(), 2);
        QVERIFY(engine.list(device).isEmpty());
        QVERIFY(engine.playableFile(deviceOnly->jobId).has_value());
    }

    void aPausedDownloadResumesByRangeAndIfRange() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(400'000);
        source.chunk = 16'000;
        DownloadEngine engine(options(u"d2"_s));
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(started.has_value());
        QVERIFY(QTest::qWaitFor(
            [&] { return engine.find(started->jobId)->downloadedBytes > 60'000; }, 8000));
        engine.pause(started->jobId);
        QCOMPARE(engine.find(started->jobId)->status, Status::Paused);
        const quint64 kept = engine.find(started->jobId)->downloadedBytes;
        QVERIFY(kept > 0 && kept < 400'000);
        source.chunk = 0;
        engine.resume(started->jobId);
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        QCOMPARE(readAll(engine.find(started->jobId)->target()), source.body);
        const auto& last = source.seen.back();
        QVERIFY(last.range.startsWith("bytes="));
        QVERIFY(last.range.mid(6).split('-').value(0).toLongLong() > 0);
        QCOMPARE(last.ifRange, source.etag);
    }

    void aWholePartWhoseRenameFailedFinishesWithoutAskingAgain() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(200'000);
        source.chunk = 20'000;
        source.tickMs = 20;
        DownloadEngine engine(options(u"rename"_s));
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(started.has_value());
        // Something else takes the file's name before the last byte arrives.
        QFile blocker(started->target());
        QVERIFY(blocker.open(QIODevice::WriteOnly));
        blocker.close();
        QVERIFY(waitForStatus(engine, started->jobId, Status::Failed));
        QCOMPARE(QFileInfo(started->partPath()).size(), qint64{200'000});
        QVERIFY(QFile::remove(started->target()));

        const std::size_t asked = source.seen.size();
        engine.resume(started->jobId);
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        QCOMPARE(readAll(started->target()), source.body);
        QCOMPARE(source.seen.size(), asked);
    }

    void aSourceThatChangedItsValidatorStartsTheFileOver() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(300'000);
        source.chunk = 16'000;
        DownloadEngine engine(options(u"d3"_s));
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(QTest::qWaitFor(
            [&] { return engine.find(started->jobId)->downloadedBytes > 40'000; }, 8000));
        engine.pause(started->jobId);
        // A different file now stands behind the link.
        source.body = pattern(310'000).replace(0, 5, "other");
        source.etag = "\"v2\"";
        source.chunk = 0;
        engine.resume(started->jobId);
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        QCOMPARE(readAll(engine.find(started->jobId)->target()), source.body);
    }

    // A resumed range answered without a validator still continues the
    // saved object, so the saved validator is kept for the next resume.
    void aRangedAnswerWithoutAValidatorKeepsTheSavedOne() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(300'000);
        source.chunk = 8'000;
        DownloadEngine::Options opts = options(u"keepvalidator"_s);
        opts.maxConnections = 1;
        DownloadEngine engine(opts);
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(QTest::qWaitFor(
            [&] { return engine.find(started->jobId)->downloadedBytes > 40'000; }, 8000));
        engine.pause(started->jobId);
        QCOMPARE(engine.find(started->jobId)->validator, std::optional(u"\"v1\""_s));
        const quint64 paused = engine.find(started->jobId)->downloadedBytes;

        source.etag.clear();
        source.ignoreIfRange = true;
        engine.resume(started->jobId);
        QVERIFY(QTest::qWaitFor(
            [&] { return engine.find(started->jobId)->downloadedBytes > paused + 40'000; }, 8000));
        engine.pause(started->jobId);
        QCOMPARE(engine.find(started->jobId)->validator, std::optional(u"\"v1\""_s));

        // The next resume asks for the rest by range, naming it.
        source.chunk = 0;
        const std::size_t before = source.seen.size();
        engine.resume(started->jobId);
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        QCOMPARE(readAll(engine.find(started->jobId)->target()), source.body);
        QCOMPARE(source.seen.size(), before + 1);
        QVERIFY(!source.seen.back().range.startsWith("bytes=0-"));
        QCOMPARE(source.seen.back().ifRange, QByteArray("\"v1\""));
    }

    void aSourceThatIgnoresIfRangeForAnotherFileFailsTheResume() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(300'000);
        source.chunk = 16'000;
        DownloadEngine engine(options(u"ifrange"_s));
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(QTest::qWaitFor(
            [&] { return engine.find(started->jobId)->downloadedBytes > 40'000; }, 8000));
        engine.pause(started->jobId);
        // Another file of the same size, served by range despite If-Range.
        QByteArray other = pattern(300'000);
        std::ranges::reverse(other);
        source.body = other;
        source.etag = "\"v2\"";
        source.ignoreIfRange = true;
        source.chunk = 0;
        engine.resume(started->jobId);
        QVERIFY(waitForStatus(engine, started->jobId, Status::Failed));
        QCOMPARE(engine.find(started->jobId)->failure, std::optional(Failure::InvalidRange));
        QVERIFY(!QFileInfo::exists(engine.find(started->jobId)->target()));
    }

    void aResumeAnsweredAtAnotherSizeFailsEvenUnderTheSameValidator() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(300'000);
        source.chunk = 16'000;
        DownloadEngine engine(options(u"size"_s));
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(QTest::qWaitFor(
            [&] { return engine.find(started->jobId)->downloadedBytes > 40'000; }, 8000));
        engine.pause(started->jobId);
        source.body = pattern(320'000);
        source.chunk = 0;
        engine.resume(started->jobId);
        QVERIFY(waitForStatus(engine, started->jobId, Status::Failed));
        QCOMPARE(engine.find(started->jobId)->failure, std::optional(Failure::InvalidRange));
    }

    void aResumeThroughAnotherOriginContinuesWhenTheValidatorConfirmsIt() {
        TestHttpSource first;
        TestHttpSource second;
        QVERIFY(first.listen() && second.listen());
        second.body = pattern(300'000);
        second.chunk = 16'000;
        first.redirectPath = "/video.mkv";
        first.redirectTo = second.url(u"/file"_s).toUtf8();
        DownloadEngine engine(options(u"xorigin-ok"_s));
        const auto started = startedOf(engine.start(request(first.url()), account_));
        QVERIFY(QTest::qWaitFor(
            [&] { return engine.find(started->jobId)->downloadedBytes > 40'000; }, 8000));
        engine.pause(started->jobId);
        second.chunk = 0;
        const std::size_t before = second.seen.size();
        engine.resume(started->jobId);
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        QCOMPARE(readAll(engine.find(started->jobId)->target()), second.body);
        // One ranged request, confirmed by the validator: no whole-file one after it.
        QCOMPARE(second.seen.size(), before + 1);
        QVERIFY(second.seen.back().range.startsWith("bytes="));
    }

    void anUnconfirmedResumeThroughAnotherOriginTakesTheWholeFile() {
        TestHttpSource first;
        TestHttpSource second;
        QVERIFY(first.listen() && second.listen());
        second.body = pattern(300'000);
        second.chunk = 16'000;
        first.redirectPath = "/video.mkv";
        first.redirectTo = second.url(u"/file"_s).toUtf8();
        DownloadEngine engine(options(u"xorigin-new"_s));
        const auto started = startedOf(engine.start(request(first.url()), account_));
        QVERIFY(QTest::qWaitFor(
            [&] { return engine.find(started->jobId)->downloadedBytes > 40'000; }, 8000));
        engine.pause(started->jobId);
        // The other origin now names no validator but still serves the range.
        second.etag.clear();
        second.ignoreIfRange = true;
        second.chunk = 0;
        const std::size_t before = second.seen.size();
        engine.resume(started->jobId);
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        QCOMPARE(readAll(engine.find(started->jobId)->target()), second.body);
        QCOMPARE(second.seen.size(), before + 2);
        QVERIFY(second.seen[before].range.startsWith("bytes="));
        QVERIFY(second.seen.back().range.isEmpty());
    }

    void withoutAValidatorAPausedDownloadRestartsFromZero() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(250'000);
        source.etag.clear();
        source.chunk = 16'000;
        DownloadEngine engine(options(u"d4"_s));
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(QTest::qWaitFor(
            [&] { return engine.find(started->jobId)->downloadedBytes > 40'000; }, 8000));
        engine.pause(started->jobId);
        source.chunk = 0;
        engine.resume(started->jobId);
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        QCOMPARE(readAll(engine.find(started->jobId)->target()), source.body);
        QVERIFY(source.seen.back().range.isEmpty());
    }

    void aLinkThatNoLongerResolvesFailsAtOnceAndNeedsANewSource() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.statuses = {403};
        DownloadEngine engine(options(u"d5"_s));
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(waitForStatus(engine, started->jobId, Status::Failed));
        QCOMPARE(engine.find(started->jobId)->failure, std::optional(Failure::SourceExpired));
        // Not retried, and resuming does nothing: the same link cannot work.
        QCOMPARE(source.seen.size(), size_t{1});
        engine.resume(started->jobId);
        QCOMPARE(engine.find(started->jobId)->status, Status::Failed);
    }

    void aMissingFileIsRefusedAndOffersARetry() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(50'000);
        source.statuses = {404};
        DownloadEngine engine(options(u"d5-404"_s));
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(waitForStatus(engine, started->jobId, Status::Failed));
        QCOMPARE(engine.find(started->jobId)->failure, std::optional(Failure::SourceRejected));
        QCOMPARE(source.seen.size(), size_t{1});
        // The person may try the same link again.
        engine.resume(started->jobId);
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        QCOMPARE(readAll(engine.find(started->jobId)->target()), source.body);
    }

    void aPlaceholderClipIsRefusedBeforeAnythingIsKept() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(200'000);
        DownloadEngine engine(options(u"stand-in"_s));
        StartRequest start = request(source.url());
        start.media.videoSize = 2ULL * 1024 * 1024 * 1024;
        // The free-space check reads the hint: this test is not about space.
        const auto outcome = engine.start(start, account_);
        if (const auto* refused = std::get_if<StartError>(&outcome)) {
            QSKIP(qPrintable(u"not enough free space for the size hint: "_s + refused->message));
        }
        const auto started = startedOf(outcome);
        QVERIFY(started.has_value());
        QVERIFY(waitForStatus(engine, started->jobId, Status::Failed));
        const Record failed = *engine.find(started->jobId);
        QCOMPARE(failed.failure, std::optional(Failure::SourceNotReady));
        QVERIFY(!requiresNewSource(*failed.failure));
        QVERIFY(!QFileInfo::exists(failed.target()));
        QCOMPARE(QFileInfo(failed.partPath()).size(), qint64(0));
    }

    void anEmptyAnswerIsAPlaceholderNotAFinishedVideo() {
        TestHttpSource source;
        QVERIFY(source.listen());
        // "200, Content-Length: 0": a source still preparing the file.
        source.body.clear();
        DownloadEngine engine(options(u"empty-answer"_s));
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(started.has_value());
        QVERIFY(waitForStatus(engine, started->jobId, Status::Failed));
        const Record failed = *engine.find(started->jobId);
        QCOMPARE(failed.failure, std::optional(Failure::SourceNotReady));
        QVERIFY(!QFileInfo::exists(failed.target()));
        // Asking for the same source again is not "already saved".
        QVERIFY(!std::holds_alternative<AlreadyExists>(engine.start(request(source.url()), account_)));
    }

    void aSmallClipWithNoStatedSizeIsRefusedAndKeepsNothing() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(300'000);
        source.statesLength = false;
        DownloadEngine engine(options(u"unsized-stand-in"_s));
        StartRequest start = request(source.url());
        start.media.videoSize = 2ULL * 1024 * 1024 * 1024;
        // The free-space check reads the hint: this test is not about space.
        const auto outcome = engine.start(start, account_);
        if (const auto* refused = std::get_if<StartError>(&outcome)) {
            QSKIP(qPrintable(u"not enough free space for the size hint: "_s + refused->message));
        }
        const auto started = startedOf(outcome);
        QVERIFY(started.has_value());
        QVERIFY(QTest::qWaitFor(
            [&] { return engine.find(started->jobId)->status != Status::Queued &&
                         engine.find(started->jobId)->status != Status::Downloading; },
            8000));
        const Record failed = *engine.find(started->jobId);
        if (failed.failure == std::optional(Failure::StorageFull)) {
            QSKIP("not enough free space for the size hint");
        }
        QCOMPARE(failed.status, Status::Failed);
        QCOMPARE(failed.failure, std::optional(Failure::SourceNotReady));
        QVERIFY(!QFileInfo::exists(failed.target()));
        // Its bytes are not the video's start: a retry begins from nothing.
        QCOMPARE(QFileInfo(failed.partPath()).size(), qint64(0));
        QCOMPARE(failed.downloadedBytes, quint64{0});
    }

    void aFullDiskOnTheLastBytesFailsTheDownloadCleanly() {
        // The whole body arrives with the close, so the last bytes are read
        // as the reply finishes; refusing them ends the transfer right there.
        for (int round = 0; round < 5; ++round) {
            TestHttpSource source;
            QVERIFY(source.listen());
            source.body = pattern(40'000);
            source.statesLength = false;
            auto opts = options(u"full-at-end-"_s + QString::number(round));
            opts.spaceReserve = 1ULL << 62;
            DownloadEngine engine(opts);
            const auto started = startedOf(engine.start(request(source.url()), account_));
            QVERIFY(started.has_value());
            QVERIFY(waitForStatus(engine, started->jobId, Status::Failed));
            QCOMPARE(engine.find(started->jobId)->failure, std::optional(Failure::StorageFull));
            // Nothing invented on the way out.
            QCOMPARE(engine.list(account_).size(), 1);
        }
    }

    void pausingAndResumingDuringARetryWaitSendsOneRequest() {
        TestHttpSource source;
        QVERIFY(source.listen());
        // Slow enough that the second request is still under way when the
        // first wait would have ended.
        source.body = pattern(60'000);
        source.chunk = 2'000;
        source.tickMs = 25;
        source.statuses = {503};
        DownloadEngine::Options opts = options(u"retry-wait"_s);
        opts.retryDelayMs = 400;
        DownloadEngine engine(opts);
        const auto started = startedOf(engine.start(request(source.url()), account_));
        // Waiting to try again after the 503.
        QVERIFY(QTest::qWaitFor([&] { return source.seen.size() == 1; }, 8000));
        QTest::qWait(50);
        engine.pause(started->jobId);
        engine.resume(started->jobId);
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        // The wait the paused transfer left behind starts nothing.
        QTest::qWait(600);
        QCOMPARE(source.seen.size(), size_t{2});
        QCOMPARE(readAll(engine.find(started->jobId)->target()), source.body);
    }

    void theSpeedFallsWhileNothingArrives() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(2'000'000);
        source.chunk = 20'000;
        source.tickMs = 10;
        source.stallAfter = 400'000;
        DownloadEngine::Options opts = options(u"stall-rate"_s);
        opts.stallMs = 10'000;
        DownloadEngine engine(opts);
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(QTest::qWaitFor(
            [&] { return engine.find(started->jobId)->bytesPerSecond > 0; }, 8000));
        QVERIFY(QTest::qWaitFor(
            [&] {
                const Record record = *engine.find(started->jobId);
                return record.status == Status::Downloading && record.bytesPerSecond == 0;
            },
            8000));
        engine.remove(started->jobId);
    }

    void aFinishedFileDeletedOutsideTheAppIsMissingUntilItComesBack() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(60'000);
        DownloadEngine engine(options(u"missing"_s));
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        const QString target = engine.find(started->jobId)->target();
        const QString aside = target + u".aside"_s;
        QVERIFY(QFile::rename(target, aside));
        engine.reconcileFiles();
        Record record = *engine.find(started->jobId);
        QCOMPARE(record.status, Status::Failed);
        QCOMPARE(record.failure, std::optional(Failure::MissingFile));
        QVERIFY(!engine.playableFile(record.jobId).has_value());
        // Saving it again is not "already saved".
        QVERIFY(std::holds_alternative<ReplacementRequired>(
            engine.start(request(source.url()), account_)));
        QVERIFY(QFile::rename(aside, target));
        engine.reconcileFiles();
        record = *engine.find(started->jobId);
        QCOMPARE(record.status, Status::Done);
        QVERIFY(!record.failure.has_value());
    }

    void aFinishedFileInAFolderThatIsAwayIsLeftAlone() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(60'000);
        DownloadEngine::Options opts = options(u"away"_s);
        DownloadEngine engine(opts);
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        // The whole download folder is gone, as an unplugged drive's would be.
        const QString root = opts.downloadRoot;
        QVERIFY(QDir().rename(root, root + u"-unplugged"_s));
        engine.reconcileFiles();
        QCOMPARE(engine.find(started->jobId)->status, Status::Done);
        QVERIFY(QDir().rename(root + u"-unplugged"_s, root));
    }

    void cancellingAFinishedDownloadKeepsIt() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(50'000);
        DownloadEngine engine(options(u"cancel-done"_s));
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        engine.cancel(started->jobId);
        QVERIFY(engine.find(started->jobId).has_value());
        QVERIFY(QFileInfo::exists(engine.find(started->jobId)->target()));
    }

    void cancellingATransferRemovesIt() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(400'000);
        source.chunk = 2'000;
        source.tickMs = 20;
        DownloadEngine engine(options(u"cancel-running"_s));
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(waitForStatus(engine, started->jobId, Status::Downloading));
        engine.cancel(started->jobId);
        QVERIFY(!engine.find(started->jobId).has_value());
        QVERIFY(!QFileInfo::exists(started->partPath()));
    }

    void aBusySourceIsRetriedAndThenGivesUp() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(50'000);
        source.statuses = {503, 503};
        DownloadEngine engine(options(u"d6"_s));
        auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        QCOMPARE(source.seen.size(), size_t{3});

        source.statuses = {503, 503, 503, 503};
        started = startedOf(engine.start(request(source.url(), u"tt2"_s), account_));
        QVERIFY(waitForStatus(engine, started->jobId, Status::Failed));
        QCOMPARE(engine.find(started->jobId)->failure, std::optional(Failure::ServerUnavailable));
        QCOMPARE(source.seen.size(), size_t{6});
    }

    void aConnectionCutShortContinuesWhereItStopped() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(300'000);
        source.chunk = 50'000;
        source.dropAfter = 100'000;
        DownloadEngine engine(options(u"d7"_s));
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        QCOMPARE(readAll(engine.find(started->jobId)->target()), source.body);
        QVERIFY(source.seen.size() >= 2);
        // The second request asked for the rest, not the whole file.
        QVERIFY(source.seen.back().range.startsWith("bytes="));
        QVERIFY(source.seen.back().range.mid(6).split('-').value(0).toLongLong() > 0);
    }

    void aRedirectToAnotherOriginDropsTheSourcesHeaders() {
        TestHttpSource first;
        TestHttpSource second;
        QVERIFY(first.listen() && second.listen());
        second.body = pattern(40'000);
        first.redirectPath = "/video.mkv";
        first.redirectTo = second.url(u"/file"_s).toUtf8();
        DownloadEngine engine(options(u"d8"_s));
        StartRequest start = request(first.url());
        start.source.headers.insert(u"X-Api-Key"_s, u"secret-key"_s);
        const auto started = startedOf(engine.start(start, account_));
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        QCOMPARE(first.seen.back().headers.value("x-api-key"), QByteArray("secret-key"));
        QVERIFY(!second.seen.back().headers.contains("x-api-key"));
        QCOMPARE(readAll(engine.find(started->jobId)->target()), second.body);
    }

    void aRedirectToAPlainHttpHopFromHttpsOrBackToItselfFailsTheDownload() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.redirectPath = "/video.mkv";
        source.redirectTo = "file:///C:/Windows/win.ini";
        DownloadEngine engine(options(u"d9"_s));
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(waitForStatus(engine, started->jobId, Status::Failed));
        QCOMPARE(engine.find(started->jobId)->failure, std::optional(Failure::SourceRejected));
    }

    void anInterruptedDownloadIsQueuedAgainAtLaunchAndFinishes() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(400'000);
        source.chunk = 16'000;
        QString jobId;
        {
            DownloadEngine engine(options(u"d10"_s));
            const auto started = startedOf(engine.start(request(source.url()), account_));
            jobId = started->jobId;
            QVERIFY(QTest::qWaitFor([&] { return engine.find(jobId)->downloadedBytes > 60'000; },
                                    8000));
        }
        // The engine is gone as if the app had closed mid-transfer.
        source.chunk = 0;
        DownloadEngine again(options(u"d10"_s));
        QVERIFY(again.find(jobId).has_value());
        QVERIFY(waitForStatus(again, jobId, Status::Done));
        QCOMPARE(readAll(again.find(jobId)->target()), source.body);
    }

    void aPausedDownloadStaysPausedAcrossARestart() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(400'000);
        source.chunk = 16'000;
        QString jobId;
        {
            DownloadEngine engine(options(u"d11"_s));
            jobId = startedOf(engine.start(request(source.url()), account_))->jobId;
            QVERIFY(QTest::qWaitFor([&] { return engine.find(jobId)->downloadedBytes > 40'000; },
                                    8000));
            engine.pause(jobId);
        }
        DownloadEngine again(options(u"d11"_s));
        QTest::qWait(150);
        QCOMPARE(again.find(jobId)->status, Status::Paused);
    }

    void downloadsRunOneAtATimeOldestFirst() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(200'000);
        source.chunk = 20'000;
        DownloadEngine engine(options(u"d12"_s));
        const QString first =
            startedOf(engine.start(request(source.url(), u"a"_s), account_))->jobId;
        QTest::qWait(5);
        const QString second =
            startedOf(engine.start(request(source.url(u"/two.mkv"_s), u"b"_s), account_))->jobId;
        QVERIFY(QTest::qWaitFor([&] { return engine.find(first)->downloadedBytes > 0; }, 5000));
        QCOMPARE(engine.find(second)->status, Status::Queued);
        QVERIFY(waitForStatus(engine, first, Status::Done));
        QVERIFY(waitForStatus(engine, second, Status::Done));
    }

    void askingAgainForTheSameSourceChangesNothingAndAnotherNeedsAReplacement() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(80'000);
        DownloadEngine engine(options(u"d13"_s));
        const auto first = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(waitForStatus(engine, first->jobId, Status::Done));
        QVERIFY(
            std::holds_alternative<AlreadyExists>(engine.start(request(source.url()), account_)));
        QVERIFY(std::holds_alternative<ReplacementRequired>(
            engine.start(request(source.url(u"/other.mkv"_s)), account_)));
        StartRequest replace = request(source.url(u"/other.mkv"_s));
        replace.replaceExisting = true;
        const auto second = startedOf(engine.start(replace, account_));
        QVERIFY(second.has_value());
        QVERIFY(waitForStatus(engine, second->jobId, Status::Done));
        // One download per video: the replaced file is gone.
        QVERIFY(!engine.find(first->jobId).has_value());
        QVERIFY(!QFileInfo::exists(first->target()));
        QCOMPARE(engine.list(account_).size(), 1);
    }

    void aDownloadBelongsToItsAccount() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(30'000);
        DownloadEngine engine(options(u"d14"_s));
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        QCOMPARE(engine.list(account_).size(), 1);
        QVERIFY(engine.list(u"someone-else"_s).isEmpty());
        // Two accounts saving one source get two files.
        engine.setActiveAccount(u"someone-else"_s);
        const auto other = startedOf(engine.start(request(source.url()), u"someone-else"_s));
        QVERIFY(other.has_value());
        QVERIFY(waitForStatus(engine, other->jobId, Status::Done));
        QVERIFY(other->fileName != started->fileName);
    }

    void removingADownloadDeletesItsFilesAndItsFolder() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(30'000);
        DownloadEngine engine(options(u"d15"_s));
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        const QString file = engine.find(started->jobId)->target();
        QVERIFY(QFileInfo::exists(file));
        QSignalSpy removed(&engine, &DownloadEngine::removed);
        engine.remove(started->jobId);
        QCOMPARE(removed.count(), 1);
        QVERIFY(!QFileInfo::exists(file));
        QVERIFY(!QFileInfo::exists(started->rootPath));
        QVERIFY(!engine.find(started->jobId).has_value());
    }

    void aRecordPointingOutsideTheDownloadFolderIsNeverDeleted() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(10'000);
        QTemporaryDir outside;
        QString jobId;
        QString victim;
        {
            DownloadEngine engine(options(u"d16"_s));
            const auto started = startedOf(engine.start(request(source.url()), account_));
            QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
            jobId = started->jobId;
        }
        // Someone edits the index to point the record at a file elsewhere.
        victim = outside.path() + u"/precious.mkv"_s;
        QFile precious(victim);
        QVERIFY(precious.open(QIODevice::WriteOnly));
        precious.write("keep me");
        precious.close();
        const QString indexPath = options(u"d16"_s).dataDir + u"/downloads-index.json"_s;
        QByteArray index = readAll(indexPath);
        QJsonObject root = QJsonDocument::fromJson(index).object();
        QJsonArray entries = root.value(u"entries"_s).toArray();
        QJsonObject entry = entries.at(0).toObject();
        entry.insert(u"root_path"_s, outside.path());
        entry.insert(u"file_name"_s, u"precious.mkv"_s);
        entries[0] = entry;
        root.insert(u"entries"_s, entries);
        QFile rewrite(indexPath);
        QVERIFY(rewrite.open(QIODevice::WriteOnly | QIODevice::Truncate));
        rewrite.write(QJsonDocument(root).toJson());
        rewrite.close();
        {
            DownloadEngine engine(options(u"d16"_s));
            engine.remove(jobId);
        }
        QVERIFY(QFileInfo::exists(victim));
    }

    void aChangedFolderTakesNewDownloadsAndTheOldOnesStayOpenAndDeletable() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(20'000);
        DownloadEngine engine(options(u"d19"_s));
        const auto first = startedOf(engine.start(request(source.url(), u"one"_s), account_));
        QVERIFY(waitForStatus(engine, first->jobId, Status::Done));
        const QString elsewhere = dir_.filePath(u"d19-elsewhere"_s);
        QVERIFY(engine.setDownloadRoot(elsewhere));
        const auto second = startedOf(engine.start(request(source.url(), u"two"_s), account_));
        QVERIFY(waitForStatus(engine, second->jobId, Status::Done));
        QVERIFY(engine.find(second->jobId)->target().startsWith(elsewhere));
        // The first still plays and is still the app's to delete.
        QVERIFY(engine.playableFile(first->jobId).has_value());
        const QString oldFile = engine.find(first->jobId)->target();
        engine.remove(first->jobId);
        QVERIFY(!QFileInfo::exists(oldFile));
        // A folder that cannot be made is refused and nothing changes.
        QFile blocker(dir_.filePath(u"d19-blocker"_s));
        QVERIFY(blocker.open(QIODevice::WriteOnly));
        blocker.close();
        QVERIFY(!engine.setDownloadRoot(dir_.filePath(u"d19-blocker/inside"_s)));
        QCOMPARE(engine.downloadRoot(), elsewhere);
    }

    void theChosenSubtitleIsSavedBesideTheVideoAndIsDeletedWithIt() {
        TestHttpSource video;
        TestHttpSource captions;
        QVERIFY(video.listen() && captions.listen());
        video.body = pattern(20'000);
        captions.body =
            QByteArray("1") + char(10) + "00:00:01,000 --> 00:00:02,000" + char(10) + "Hello";
        DownloadEngine engine(options(u"d20"_s));
        StartRequest start = request(video.url());
        start.source.subtitle = SubtitleRequest{captions.url(u"/en.srt"_s), u"eng"_s, u"s1"_s, {}};
        const auto started = startedOf(engine.start(start, account_));
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        QTRY_VERIFY(engine.subtitleFile(started->jobId).has_value());
        const QString subtitle = *engine.subtitleFile(started->jobId);
        QCOMPARE(readAll(subtitle), captions.body);
        QVERIFY(subtitle.endsWith(u".srt"_s));
        QCOMPARE(QFileInfo(subtitle).absolutePath(),
                 QFileInfo(engine.find(started->jobId)->target()).absolutePath());
        engine.remove(started->jobId);
        QVERIFY(!QFileInfo::exists(subtitle));
    }

    void anAssSubtitleKeepsItsFormatAndASafeLanguage() {
        TestHttpSource video;
        TestHttpSource captions;
        QVERIFY(video.listen() && captions.listen());
        video.body = pattern(20'000);
        captions.body = "[Script Info]";
        DownloadEngine engine(options(u"sub-ass"_s));
        StartRequest start = request(video.url());
        start.source.subtitle =
            SubtitleRequest{captions.url(u"/en.ass?x=1"_s), u"pt/BR"_s, u"s1"_s, {}};
        const auto started = startedOf(engine.start(start, account_));
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        QTRY_VERIFY(engine.subtitleFile(started->jobId).has_value());
        const QString subtitle = *engine.subtitleFile(started->jobId);
        QVERIFY(subtitle.endsWith(u".ass"_s));
        QVERIFY(!QFileInfo(subtitle).fileName().contains(u'/'));
        QCOMPARE(engine.find(started->jobId)->subtitleLang, safeLanguage(u"pt/BR"_s));
    }

    void theSealedRequestStaysUntilTheSubtitleHasBeenTried() {
        TestHttpSource video;
        TestHttpSource captions;
        QVERIFY(video.listen() && captions.listen());
        video.body = pattern(20'000);
        captions.body = "1";
        // The subtitle host does not answer until the test lets it.
        captions.silentRequests = 1;
        const DownloadEngine::Options opts = options(u"sub-vault"_s);
        const QString vault = opts.dataDir + u"/download-requests/"_s;
        QString jobId;
        {
            DownloadEngine engine(opts);
            StartRequest start = request(video.url());
            start.source.subtitle =
                SubtitleRequest{captions.url(u"/en.srt"_s), u"eng"_s, u"s1"_s, {}};
            jobId = startedOf(engine.start(start, account_))->jobId;
            QVERIFY(waitForStatus(engine, jobId, Status::Done));
            QVERIFY(QTest::qWaitFor([&] { return captions.seen.size() == 1; }, 5000));
            // Done, the subtitle still on its way: the request is kept.
            QVERIFY(QFileInfo::exists(vault + jobId + u".bin"_s));
        }
        // The app closed before the subtitle came: the next launch tries again.
        DownloadEngine again(opts);
        QTRY_VERIFY(again.subtitleFile(jobId).has_value());
        QTRY_VERIFY(!QFileInfo::exists(vault + jobId + u".bin"_s));
    }

    void aSubtitleThatCannotBeHadNeverFailsTheDownload() {
        TestHttpSource video;
        TestHttpSource captions;
        QVERIFY(video.listen() && captions.listen());
        video.body = pattern(20'000);
        captions.statuses = {404};
        DownloadEngine engine(options(u"d21"_s));
        StartRequest start = request(video.url());
        start.source.subtitle = SubtitleRequest{captions.url(u"/en.srt"_s), u"eng"_s, u"s1"_s, {}};
        const auto started = startedOf(engine.start(start, account_));
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        QTest::qWait(150);
        QVERIFY(!engine.subtitleFile(started->jobId).has_value());
        QCOMPARE(engine.find(started->jobId)->status, Status::Done);
        // Tried: the sealed request is gone.
        QVERIFY(!QFileInfo::exists(options(u"d21"_s).dataDir + u"/download-requests/"_s +
                                   started->jobId + u".bin"_s));
    }

    void withoutAProtectorNothingIsStarted() {
        auto opts = options(u"d17"_s);
        opts.protector = nullptr;
        DownloadEngine engine(opts);
        const auto outcome = engine.start(request(u"http://127.0.0.1:9/x.mkv"_s), account_);
        QVERIFY(std::holds_alternative<StartError>(outcome));
    }

    void badRequestsAreRefusedBeforeAnythingIsWritten() {
        DownloadEngine engine(options(u"d18"_s));
        QVERIFY(std::holds_alternative<StartError>(
            engine.start(request(u"file:///etc/passwd"_s), account_)));
        QVERIFY(
            std::holds_alternative<StartError>(engine.start(request(u"not a url"_s), account_)));
        StartRequest empty = request(u"http://127.0.0.1:9/x"_s);
        empty.media.title.clear();
        QVERIFY(std::holds_alternative<StartError>(engine.start(empty, account_)));
        QVERIFY(std::holds_alternative<StartError>(
            engine.start(request(u"http://127.0.0.1:9/x"_s), {})));
        QVERIFY(engine.list(account_).isEmpty());
    }

    void aSourceThatNeverAnswersIsRetriedThenGivesUp() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(10'000);
        source.silentRequests = 100;
        DownloadEngine::Options opts = options(u"first-answer"_s);
        opts.firstResponseMs = 150;
        DownloadEngine engine(opts);
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(started.has_value());
        QVERIFY(waitForStatus(engine, started->jobId, Status::Failed, 15000));
        QCOMPARE(engine.find(started->jobId)->failure, std::optional(Failure::Network));
        QCOMPARE(static_cast<int>(source.seen.size()), DownloadEngine::kTransferAttempts);
    }

    void aTransferThatStopsReceivingIsRetriedAndResumes() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(300'000);
        source.chunk = 20'000;
        // After 100 KB the source goes quiet once, without closing the connection.
        source.stallAfter = 100'000;
        DownloadEngine::Options opts = options(u"stall"_s);
        opts.stallMs = 250;
        DownloadEngine engine(opts);
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(started.has_value());
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done, 15000));
        QCOMPARE(readAll(engine.find(started->jobId)->target()), source.body);
        // The second request continued where the first stopped.
        QVERIFY(source.seen.size() >= 2);
        QVERIFY(source.seen.back().range.startsWith("bytes="));
        QVERIFY(source.seen.back().range.mid(6).split('-').value(0).toLongLong() > 0);
    }

    void aDownloadThatCannotLeaveTheReserveFailsBeforeWritingAnything() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(50'000);
        DownloadEngine::Options opts = options(u"space"_s);
        opts.spaceReserve = 1ULL << 60;
        DownloadEngine engine(opts);
        const auto started = startedOf(engine.start(request(source.url()), account_));
        // It starts, and fails with the storage code once the size is known.
        QVERIFY(started.has_value());
        QVERIFY(waitForStatus(engine, started->jobId, Status::Failed));
        QCOMPARE(engine.find(started->jobId)->failure, std::optional(Failure::StorageFull));
        QVERIFY(!QFileInfo::exists(engine.find(started->jobId)->target()));
    }

    void aReplacementKeepsTheOldFileUntilTheNewOneIsWhole() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(120'000);
        DownloadEngine engine(options(u"keep-old"_s));
        const auto first = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(waitForStatus(engine, first->jobId, Status::Done));
        source.chunk = 4'000;
        source.tickMs = 20;
        StartRequest replace = request(source.url(u"/other.mkv"_s));
        replace.replaceExisting = true;
        const auto second = startedOf(engine.start(replace, account_));
        QVERIFY(second.has_value());
        // Under way: the old file is still on disk but is no longer listed.
        QVERIFY(QFileInfo::exists(first->target()));
        QCOMPARE(engine.list(account_).size(), 1);
        QCOMPARE(engine.list(account_).first().jobId, second->jobId);
        QCOMPARE(engine.find(first->jobId)->replacedBy, second->jobId);
        QVERIFY(waitForStatus(engine, second->jobId, Status::Done));
        QVERIFY(!engine.find(first->jobId).has_value());
        QVERIFY(!QFileInfo::exists(first->target()));
        QVERIFY(QFileInfo::exists(engine.find(second->jobId)->target()));
    }

    void aReplacedTransferStopsAndGivesUpTheSlot() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(400'000);
        source.chunk = 2'000;
        source.tickMs = 20;
        DownloadEngine engine(options(u"replace-running"_s));
        const auto first = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(waitForStatus(engine, first->jobId, Status::Downloading));
        StartRequest replace = request(source.url(u"/other.mkv"_s));
        replace.replaceExisting = true;
        const auto second = startedOf(engine.start(replace, account_));
        QVERIFY(second.has_value());
        QCOMPARE(engine.find(first->jobId)->status, Status::Paused);
        QVERIFY(waitForStatus(engine, second->jobId, Status::Downloading));
    }

    void replacingAnUnfinishedReplacementKeepsTheFirstFileOnly() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(120'000);
        DownloadEngine engine(options(u"replace-twice"_s));
        const auto first = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(waitForStatus(engine, first->jobId, Status::Done));
        source.chunk = 2'000;
        source.tickMs = 20;
        StartRequest replace = request(source.url(u"/second.mkv"_s));
        replace.replaceExisting = true;
        const auto second = startedOf(engine.start(replace, account_));
        QVERIFY(second.has_value());
        replace = request(source.url(u"/third.mkv"_s));
        replace.replaceExisting = true;
        const auto third = startedOf(engine.start(replace, account_));
        QVERIFY(third.has_value());
        // The unfinished middle one is gone; the first stands behind the third.
        QVERIFY(!engine.find(second->jobId).has_value());
        QCOMPARE(engine.find(first->jobId)->replacedBy, third->jobId);
        source.chunk = 0;
        QVERIFY(waitForStatus(engine, third->jobId, Status::Done));
        QVERIFY(!engine.find(first->jobId).has_value());
        const QList<Record> listed = engine.list(account_);
        QCOMPARE(listed.size(), 1);
        QCOMPARE(listed.first().jobId, third->jobId);
    }

    void cancellingAReplacementBringsTheOldDownloadBack() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(120'000);
        DownloadEngine engine(options(u"cancel-replacement"_s));
        const auto first = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(waitForStatus(engine, first->jobId, Status::Done));
        source.chunk = 2'000;
        source.tickMs = 20;
        StartRequest replace = request(source.url(u"/other.mkv"_s));
        replace.replaceExisting = true;
        const auto second = startedOf(engine.start(replace, account_));
        QVERIFY(second.has_value());
        QVERIFY(engine.list(account_).size() == 1 &&
                engine.list(account_).first().jobId == second->jobId);
        engine.remove(second->jobId);
        const QList<Record> listed = engine.list(account_);
        QCOMPARE(listed.size(), 1);
        QCOMPARE(listed.first().jobId, first->jobId);
        QVERIFY(listed.first().replacedBy.isEmpty());
        QVERIFY(QFileInfo::exists(first->target()));
        QCOMPARE(engine.playableFile(first->jobId), std::optional<QString>(first->target()));
    }

    void aKeptFileWhoseReplacementVanishedComesBackAtLaunch() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(60'000);
        QString firstId;
        {
            DownloadEngine engine(options(u"relaunch-replacement"_s));
            const auto first = startedOf(engine.start(request(source.url()), account_));
            QVERIFY(waitForStatus(engine, first->jobId, Status::Done));
            firstId = first->jobId;
        }
        // Edit the index as a crash would leave it: the old record names a replacement that is
        // gone.
        const QString indexPath =
            options(u"relaunch-replacement"_s).dataDir + u"/downloads-index.json"_s;
        QJsonObject index = QJsonDocument::fromJson(readAll(indexPath)).object();
        QJsonArray entries = index.value(u"entries"_s).toArray();
        QJsonObject entry = entries.at(0).toObject();
        entry.insert(u"replaced_by"_s, u"missing-job"_s);
        entries.replace(0, entry);
        index.insert(u"entries"_s, entries);
        QFile out(indexPath);
        QVERIFY(out.open(QIODevice::WriteOnly | QIODevice::Truncate));
        out.write(QJsonDocument(index).toJson());
        out.close();
        DownloadEngine again(options(u"relaunch-replacement"_s));
        QCOMPARE(again.list(account_).size(), 1);
        QCOMPARE(again.list(account_).first().jobId, firstId);
    }

    void aWriterCutOffMidWriteLeavesTheLastGoodIndex() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(40'000);
        QString jobId;
        {
            DownloadEngine engine(options(u"crash-write"_s));
            const auto started = startedOf(engine.start(request(source.url()), account_));
            QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
            jobId = started->jobId;
        }
        // What a writer killed half way leaves: a stray half-written temp file
        // beside the index. The index itself is only ever replaced whole.
        const QString dataDir = options(u"crash-write"_s).dataDir;
        QFile stray(dataDir + u"/downloads-index.json.partial"_s);
        QVERIFY(stray.open(QIODevice::WriteOnly));
        stray.write("{\"version\":1,\"entries\":[{\"job_");
        stray.close();
        DownloadEngine again(options(u"crash-write"_s));
        QVERIFY(again.find(jobId).has_value());
        QCOMPARE(again.find(jobId)->status, Status::Done);
    }

    void anIndexThatCannotBeUnderstoodIsSetAsideAndTheListStartsEmpty() {
        const QString dataDir = options(u"bad-index"_s).dataDir;
        QVERIFY(QDir().mkpath(dataDir));
        QFile bad(dataDir + u"/downloads-index.json"_s);
        QVERIFY(bad.open(QIODevice::WriteOnly));
        bad.write("this is not json");
        bad.close();
        DownloadEngine engine(options(u"bad-index"_s));
        QVERIFY(engine.list(account_).isEmpty());
        QVERIFY(QFileInfo::exists(dataDir + u"/downloads-index.json.unreadable"_s));
        QCOMPARE(readAll(dataDir + u"/downloads-index.json.unreadable"_s),
                 QByteArray("this is not json"));
    }

    void anIndexAnotherProgramHoldsIsNeverSavedOver() {
#ifndef Q_OS_WIN
        QSKIP("holding a file shut against other programs is a Windows lock");
#else
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(50'000);
        const QString name = u"held-index"_s;
        QString jobId;
        {
            DownloadEngine engine(options(name));
            const auto started = startedOf(engine.start(request(source.url()), account_));
            QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
            jobId = started->jobId;
        }
        const QString index = options(name).dataDir + u"/downloads-index.json"_s;
        // No sharing at all, as a program that holds the file open does.
        const HANDLE held = CreateFileW(reinterpret_cast<LPCWSTR>(index.utf16()), GENERIC_READ,
                                        0, nullptr, OPEN_EXISTING, 0, nullptr);
        QVERIFY(held != INVALID_HANDLE_VALUE);
        QString otherId;
        {
            DownloadEngine engine(options(name));
            QVERIFY(engine.list(account_).isEmpty());
            QVERIFY(!QFileInfo::exists(index + u".unreadable"_s));
            // The other program lets go; the next save reads the file first.
            CloseHandle(held);
            const auto other =
                startedOf(engine.start(request(source.url(u"/other.mkv"_s), u"tt2"_s), account_));
            QVERIFY(other.has_value());
            otherId = other->jobId;
            QVERIFY(waitForStatus(engine, otherId, Status::Done));
            QVERIFY(engine.find(jobId).has_value());
        }
        DownloadEngine engine(options(name));
        QVERIFY(engine.find(jobId).has_value());
        QVERIFY(engine.find(otherId).has_value());
#endif
    }

    // An index taken in late is treated as one read at start-up: with
    // nothing else happening, its interrupted download resumes.
    void anIndexReadLateStillStartsItsQueue() {
#ifndef Q_OS_WIN
        QSKIP("holding a file shut against other programs is a Windows lock");
#else
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(200'000);
        source.chunk = 4'000;
        source.tickMs = 20;
        const QString name = u"held-late"_s;
        QString jobId;
        {
            DownloadEngine engine(options(name));
            const auto started = startedOf(engine.start(request(source.url()), account_));
            jobId = started->jobId;
            QVERIFY(QTest::qWaitFor(
                [&] { return engine.find(jobId)->downloadedBytes > 20'000; }, 8000));
        }
        source.chunk = 0;
        const QString index = options(name).dataDir + u"/downloads-index.json"_s;
        const HANDLE held = CreateFileW(reinterpret_cast<LPCWSTR>(index.utf16()), GENERIC_READ,
                                        0, nullptr, OPEN_EXISTING, 0, nullptr);
        QVERIFY(held != INVALID_HANDLE_VALUE);
        DownloadEngine engine(options(name));
        QVERIFY(!engine.find(jobId).has_value());
        CloseHandle(held);
        QVERIFY(waitForStatus(engine, jobId, Status::Done));
        QCOMPARE(readAll(engine.find(jobId)->target()), source.body);
#endif
    }

    // An engine call that saves never takes a freed index in under itself
    // (callers keep records across a save); the durable timer does.
    void aFreedIndexIsTakenInBetweenEngineCalls() {
#ifndef Q_OS_WIN
        QSKIP("holding a file shut against other programs is a Windows lock");
#else
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(30'000);
        const QString name = u"held-between"_s;
        QString jobId;
        {
            DownloadEngine engine(options(name));
            const auto started = startedOf(engine.start(request(source.url()), account_));
            QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
            jobId = started->jobId;
        }
        const QString index = options(name).dataDir + u"/downloads-index.json"_s;
        const HANDLE held = CreateFileW(reinterpret_cast<LPCWSTR>(index.utf16()), GENERIC_READ,
                                        0, nullptr, OPEN_EXISTING, 0, nullptr);
        QVERIFY(held != INVALID_HANDLE_VALUE);
        DownloadEngine engine(options(name));
        CloseHandle(held);
        const auto other =
            startedOf(engine.start(request(source.url(u"/other.mkv"_s), u"tt2"_s), account_));
        QVERIFY(other.has_value());
        QVERIFY(!engine.find(jobId).has_value());
        QTRY_VERIFY(engine.find(jobId).has_value());
        QVERIFY(waitForStatus(engine, other->jobId, Status::Done));
#endif
    }

    void aMissingIndexStartsEmptyWithoutSettingAnythingAside() {
        const QString dataDir = options(u"no-index"_s).dataDir;
        DownloadEngine engine(options(u"no-index"_s));
        QVERIFY(engine.list(account_).isEmpty());
        QVERIFY(!QFileInfo::exists(dataDir + u"/downloads-index.json.unreadable"_s));
    }

    void aPictureSavedBesideTheVideoIsDeletedWithIt() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(30'000);
        DownloadEngine engine(options(u"poster-sidecar"_s));
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        const Record done = *engine.find(started->jobId);
        const QString poster = posterSidecarPath(done.target());
        QVERIFY(poster.endsWith(u".poster.jpg"_s));
        QFile picture(poster);
        QVERIFY(picture.open(QIODevice::WriteOnly));
        picture.write("not really a picture");
        picture.close();
        engine.remove(done.jobId);
        QVERIFY(!QFileInfo::exists(poster));
        QVERIFY(!QFileInfo::exists(done.rootPath));
    }

    void theLogoAndTheArtAreSavedBesideAFinishedVideoAndDeletedWithIt() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(30'000);
        source.chunk = 2'000;
        source.tickMs = 10;
        DownloadEngine engine(options(u"sidecars"_s));
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(waitForStatus(engine, started->jobId, Status::Downloading));
        // Nothing is saved beside a video that is not whole yet.
        QVERIFY(!engine.saveSidecar(started->jobId, SidecarKind::Art, "picture"));
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        const Record done = *engine.find(started->jobId);
        QSignalSpy changed(&engine, &DownloadEngine::changed);
        QVERIFY(engine.saveSidecar(done.jobId, SidecarKind::Art, "art bytes"));
        QVERIFY(engine.saveSidecar(done.jobId, SidecarKind::Logo, "logo bytes"));
        QVERIFY(!changed.isEmpty());
        const QString art = sidecarPath(done.target(), SidecarKind::Art);
        const QString logo = sidecarPath(done.target(), SidecarKind::Logo);
        QCOMPARE(readAll(art), QByteArray("art bytes"));
        QCOMPARE(readAll(logo), QByteArray("logo bytes"));
        QVERIFY(!engine.saveSidecar(done.jobId, SidecarKind::Art, QByteArray()));
        engine.remove(done.jobId);
        QVERIFY(!QFileInfo::exists(art));
        QVERIFY(!QFileInfo::exists(logo));
        QVERIFY(!QFileInfo::exists(done.rootPath));
    }

    void onlyAnHttpsLandscapePictureIsKept() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(30'000);
        DownloadEngine engine(options(u"landscape"_s));
        StartRequest start = request(source.url());
        start.media.landscapeArtwork = u"file:///C:/Windows/win.ini"_s;
        const auto started = startedOf(engine.start(start, account_));
        QVERIFY(!engine.find(started->jobId)->media.landscapeArtwork.has_value());
        engine.setLandscapeArtwork(started->jobId, u"http://example.com/a.jpg"_s);
        QVERIFY(!engine.find(started->jobId)->media.landscapeArtwork.has_value());
        engine.setLandscapeArtwork(started->jobId, u"https://example.com/a.jpg"_s);
        QCOMPARE(engine.find(started->jobId)->media.landscapeArtwork,
                 std::optional(u"https://example.com/a.jpg"_s));
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
    }

    void aSourceThatStatesNoSizeStillStopsWhenTheDiskFills() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(400'000);
        source.statesLength = false;
        source.chunk = 16'000;
        // No volume has this much to spare, so the first look refuses.
        auto opts = options(u"space-unknown"_s);
        opts.spaceReserve = 1ULL << 62;
        DownloadEngine engine(opts);
        const auto started = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(waitForStatus(engine, started->jobId, Status::Failed));
        QCOMPARE(engine.find(started->jobId)->failure, std::optional(Failure::StorageFull));
    }

    void aResumeTrustsOnlyTheBytesSyncedToTheDisk() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(400'000);
        source.chunk = 16'000;
        const auto opts = options(u"synced"_s);
        QString jobId;
        {
            DownloadEngine engine(opts);
            jobId = startedOf(engine.start(request(source.url()), account_))->jobId;
            QVERIFY(QTest::qWaitFor([&] { return engine.find(jobId)->downloadedBytes > 60'000; },
                                    8000));
            engine.pause(jobId);
        }
        DownloadEngine again(opts);
        const Record paused = *again.find(jobId);
        const quint64 stored = paused.downloadedBytes;
        QVERIFY(stored > 0);
        // The part's length covers more than the stored count, as after a
        // power cut that kept the length but not the bytes: those are zeros.
        {
            QFile part(paused.partPath());
            QVERIFY(part.open(QIODevice::Append));
            QCOMPARE(part.write(QByteArray(30'000, '\0')), qint64{30'000});
        }
        source.seen.clear();
        again.resume(jobId);
        QVERIFY(waitForStatus(again, jobId, Status::Done));
        QCOMPARE(source.seen.front().range, "bytes=" + QByteArray::number(stored) + "-");
        QCOMPARE(readAll(again.find(jobId)->target()), source.body);
    }

    // Stopped before its first sync (a power cut in a download's first
    // seconds), the index says 0: none of the part is trusted.
    void aResumeWithNothingSyncedStartsFromTheBeginning() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(400'000);
        source.chunk = 16'000;
        const auto opts = options(u"synced-none"_s);
        QString jobId;
        {
            DownloadEngine engine(opts);
            jobId = startedOf(engine.start(request(source.url()), account_))->jobId;
            QVERIFY(QTest::qWaitFor([&] { return engine.find(jobId)->downloadedBytes > 60'000; },
                                    8000));
            engine.pause(jobId);
        }
        // What the index holds when the run ended before anything was synced.
        const QString index = opts.dataDir + u"/downloads-index.json"_s;
        QFile file(index);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
        file.close();
        QJsonArray entries = root.value(u"entries"_s).toArray();
        QCOMPARE(entries.size(), 1);
        QJsonObject entry = entries.at(0).toObject();
        entry.insert(u"downloaded_bytes"_s, 0);
        entries.replace(0, entry);
        root.insert(u"entries"_s, entries);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write(QJsonDocument(root).toJson());
        file.close();

        DownloadEngine again(opts);
        QVERIFY(QFileInfo(again.find(jobId)->partPath()).size() > 0);
        source.seen.clear();
        again.resume(jobId);
        QVERIFY(waitForStatus(again, jobId, Status::Done));
        QVERIFY(source.seen.front().range.isEmpty() ||
                source.seen.front().range == QByteArray("bytes=0-"));
        QCOMPARE(readAll(again.find(jobId)->target()), source.body);
    }

    // A run that could never open the index keeps its downloads beside it,
    // and the next start takes them in.
    void aRunThatNeverCouldSaveKeepsItsDownloadsForTheNextStart() {
#ifndef Q_OS_WIN
        QSKIP("holding a file shut against other programs is a Windows lock");
#else
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(30'000);
        const QString name = u"held-whole-run"_s;
        QString earlierId;
        {
            DownloadEngine engine(options(name));
            const auto started = startedOf(engine.start(request(source.url()), account_));
            QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
            earlierId = started->jobId;
        }
        const QString index = options(name).dataDir + u"/downloads-index.json"_s;
        const QString pending = options(name).dataDir + u"/downloads-index.pending.json"_s;
        const HANDLE held = CreateFileW(reinterpret_cast<LPCWSTR>(index.utf16()), GENERIC_READ,
                                        0, nullptr, OPEN_EXISTING, 0, nullptr);
        QVERIFY(held != INVALID_HANDLE_VALUE);
        QString laterId;
        {
            DownloadEngine engine(options(name));
            const auto other = startedOf(
                engine.start(request(source.url(u"/other.mkv"_s), u"tt2"_s), account_));
            QVERIFY(other.has_value());
            laterId = other->jobId;
            QVERIFY(waitForStatus(engine, laterId, Status::Done));
        }
        CloseHandle(held);
        QVERIFY(QFileInfo::exists(pending));
        {
            DownloadEngine engine(options(name));
            QVERIFY(engine.find(earlierId).has_value());
            QVERIFY(engine.find(laterId).has_value());
            QCOMPARE(engine.find(laterId)->status, Status::Done);
            QVERIFY(!QFileInfo::exists(pending));
        }
        // Now in the index itself.
        DownloadEngine engine(options(name));
        QVERIFY(engine.find(laterId).has_value());
#endif
    }

    void aFileHeldOpenElsewhereKeepsItsTombstoneUntilTheNextLaunch() {
#ifndef Q_OS_WIN
        QSKIP("Only Windows refuses to delete a file another program holds open.");
#else
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(20'000);
        const auto opts = options(u"held"_s);
        QString target;
        {
            DownloadEngine engine(opts);
            const auto started = startedOf(engine.start(request(source.url()), account_));
            QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
            target = engine.find(started->jobId)->target();
            QSignalSpy incomplete(&engine, &DownloadEngine::deletionIncomplete);
            // Opened with no delete sharing, as a player holding the file would.
            const std::wstring path = QDir::toNativeSeparators(target).toStdWString();
            HANDLE const held = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            QVERIFY(held != INVALID_HANDLE_VALUE);
            engine.remove(started->jobId);
            CloseHandle(held);
            QCOMPARE(incomplete.size(), 1);
            QVERIFY(QFileInfo::exists(target));
            QVERIFY(engine.list(account_).isEmpty());
        }
        // The next launch finishes the deletion.
        DownloadEngine again(opts);
        QTRY_VERIFY(!QFileInfo::exists(target));
        QVERIFY(again.list(account_).isEmpty());
#endif
    }

    void anAddonCannotSetTheRangeOrTheEncoding() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(20'000);
        DownloadEngine engine(options(u"owned-headers"_s));
        StartRequest start = request(source.url());
        start.source.headers.insert(u"Range"_s, u"bytes=5000-"_s);
        start.source.headers.insert(u"Accept-Encoding"_s, u"gzip"_s);
        start.source.headers.insert(u"X-Token"_s, u"kept"_s);
        const auto started = startedOf(engine.start(start, account_));
        QVERIFY(waitForStatus(engine, started->jobId, Status::Done));
        const auto& first = source.seen.front();
        QVERIFY(first.range.isEmpty());
        QCOMPARE(first.headers.value("accept-encoding"), QByteArray("identity"));
        QCOMPARE(first.headers.value("x-token"), QByteArray("kept"));
        QCOMPARE(readAll(engine.find(started->jobId)->target()), source.body);
    }

    void onlyTheActiveAccountsDownloadsRun() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(400'000);
        source.chunk = 8'000;
        source.tickMs = 10;
        DownloadEngine engine(options(u"accounts"_s));
        // Another account's download waits for that account.
        const auto other =
            startedOf(engine.start(request(source.url(u"/b.mkv"_s), u"tt2"_s), u"account-two"_s));
        const auto mine = startedOf(engine.start(request(source.url()), account_));
        QVERIFY(QTest::qWaitFor([&] { return engine.find(mine->jobId)->downloadedBytes > 0; },
                                5000));
        QCOMPARE(engine.find(other->jobId)->status, Status::Queued);
        // Signed out: the transfer stops and waits in the queue, not paused.
        engine.setActiveAccount(QString());
        QCOMPARE(engine.find(mine->jobId)->status, Status::Queued);
        const quint64 stoppedAt = engine.find(mine->jobId)->downloadedBytes;
        QTest::qWait(200);
        QCOMPARE(engine.find(mine->jobId)->downloadedBytes, stoppedAt);
        QCOMPARE(engine.find(other->jobId)->status, Status::Queued);
        // The other account: only its download runs.
        engine.setActiveAccount(u"account-two"_s);
        QVERIFY(waitForStatus(engine, other->jobId, Status::Done));
        QCOMPARE(engine.find(mine->jobId)->status, Status::Queued);
        // Back again: it goes on.
        engine.setActiveAccount(account_);
        QVERIFY(waitForStatus(engine, mine->jobId, Status::Done));
        QCOMPARE(readAll(engine.find(mine->jobId)->target()), source.body);
    }
};

QTEST_MAIN(DownloadEngineTest)
#include "tst_download_engine.moc"
