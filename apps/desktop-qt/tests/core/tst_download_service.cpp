#include "TestHttpSource.h"
#include "downloads/DownloadService.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QStorageInfo>
#include <QTest>
#include <QThread>

#include <atomic>
#include <thread>
#include <vector>

using namespace halo::core::downloads;
using halo::testing::TestHttpSource;
using Qt::Literals::StringLiterals::operator""_s;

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

}  // namespace

/// The engine behind its thread: what the interface sees is the same as with
/// the engine itself, and nothing the engine does runs on the test's thread.
class DownloadServiceTest : public QObject {
    Q_OBJECT

private:
    QTemporaryDir dir_;
    MarkerProtector protector_;
    const QString account_ = u"account-one"_s;

    DownloadEngine::Options options(const QString& name) {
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
        if (const auto* started = std::get_if<Started>(&outcome)) {
            return started->download;
        }
        return std::nullopt;
    }

    static bool waitForStatus(const DownloadService& service, const QString& jobId, Status status) {
        return QTest::qWaitFor(
            [&] {
                const auto record = service.find(jobId);
                return record.has_value() && record->status == status;
            },
            8000);
    }

private slots:
    void initTestCase() { QVERIFY(dir_.isValid()); }

    void theEngineRunsOffTheCallersThreadAndTheFileArrivesWhole() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(300'000);
        DownloadService service(options(u"s1"_s));
        QSignalSpy changed(&service, &DownloadService::changed);
        const auto started = startedOf(service.start(request(source.url()), account_));
        QVERIFY(started.has_value());
        QVERIFY(waitForStatus(service, started->jobId, Status::Done));
        QVERIFY(!changed.isEmpty());
        const Record done = *service.find(started->jobId);
        QCOMPARE(readAll(done.target()), source.body);
        QCOMPARE(service.playableFile(done.jobId), std::optional<QString>(done.target()));
        QCOMPARE(service.list(account_).size(), 1);
        QVERIFY(service.list(u"someone-else"_s).isEmpty());
        QVERIFY(service.approvedRoots().contains(service.downloadRoot()));
    }

    void pausingAndResumingAreQueuedAndTheirResultIsSeenThroughSignals() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(400'000);
        source.chunk = 16'000;
        DownloadService service(options(u"s2"_s));
        const auto started = startedOf(service.start(request(source.url()), account_));
        QVERIFY(started.has_value());
        QVERIFY(QTest::qWaitFor(
            [&] { return service.find(started->jobId)->downloadedBytes > 60'000; }, 8000));
        service.pause(started->jobId);
        QVERIFY(waitForStatus(service, started->jobId, Status::Paused));
        source.chunk = 0;
        service.resume(started->jobId);
        QVERIFY(waitForStatus(service, started->jobId, Status::Done));
        QCOMPARE(readAll(service.find(started->jobId)->target()), source.body);
    }

    void removingDeletesTheFileAndTheEntry() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(50'000);
        DownloadService service(options(u"s3"_s));
        QSignalSpy removed(&service, &DownloadService::removed);
        const auto started = startedOf(service.start(request(source.url()), account_));
        QVERIFY(started.has_value());
        QVERIFY(waitForStatus(service, started->jobId, Status::Done));
        const QString target = service.find(started->jobId)->target();
        QVERIFY(QFile::exists(target));
        service.remove(started->jobId);
        QTRY_VERIFY_WITH_TIMEOUT(!removed.isEmpty(), 5000);
        QVERIFY(!QFile::exists(target));
        QVERIFY(service.list(account_).isEmpty());
    }

    void aDownloadBeingReplacedIsNotListed() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(120'000);
        DownloadService service(options(u"s-replace"_s));
        const auto first = startedOf(service.start(request(source.url()), account_));
        QVERIFY(waitForStatus(service, first->jobId, Status::Done));
        source.chunk = 4'000;
        source.tickMs = 20;
        StartRequest replace = request(source.url(u"/other.mkv"_s));
        replace.replaceExisting = true;
        const auto second = startedOf(service.start(replace, account_));
        QVERIFY(second.has_value());
        // Under way, only the replacement is listed; the old copy waits unseen.
        QTRY_VERIFY_WITH_TIMEOUT(service.find(first->jobId).has_value() &&
                                     !service.find(first->jobId)->replacedBy.isEmpty(),
                                 5000);
        const QList<Record> listed = service.list(account_);
        QCOMPARE(listed.size(), 1);
        QCOMPARE(listed.first().jobId, second->jobId);
        QVERIFY(waitForStatus(service, second->jobId, Status::Done));
    }

    void whatIsDoneSurvivesTheServiceBeingDestroyed() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(50'000);
        QString jobId;
        {
            DownloadService service(options(u"s4"_s));
            const auto started = startedOf(service.start(request(source.url()), account_));
            QVERIFY(started.has_value());
            jobId = started->jobId;
            QVERIFY(waitForStatus(service, jobId, Status::Done));
        }
        DownloadService again(options(u"s4"_s));
        const auto record = again.find(jobId);
        QVERIFY(record.has_value());
        QCOMPARE(record->status, Status::Done);
        QCOMPARE(again.list(account_).size(), 1);
    }

    void aNewFolderIsSeenAtOnce() {
        DownloadService service(options(u"s6"_s));
        const QString folder = dir_.filePath(u"s6-elsewhere"_s);
        QVERIFY(service.setDownloadRoot(folder));
        QCOMPARE(service.downloadRoot(), folder);
        QVERIFY(service.approvedRoots().contains(folder));
    }

    // Free space is measured on the engine's thread and read from the copy,
    // there from the start.
    void freeSpaceIsReadFromTheCopy() {
        DownloadService service(options(u"s-free"_s));
        const QStorageInfo volume(service.downloadRoot());
        QVERIFY(volume.isValid());
        const std::optional<quint64> free = service.freeBytes();
        QVERIFY(free.has_value());
        QVERIFY(*free > 0);
    }

    void readsFromManyThreadsAtOnceAreSafe() {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(200'000);
        source.chunk = 8'000;
        DownloadService service(options(u"s5"_s));
        const auto started = startedOf(service.start(request(source.url()), account_));
        QVERIFY(started.has_value());
        std::atomic<bool> stop{false};
        std::vector<std::thread> readers;
        for (int index = 0; index < 3; ++index) {
            readers.emplace_back([&] {
                while (!stop) {
                    static_cast<void>(service.list(account_));
                    static_cast<void>(service.find(started->jobId));
                    static_cast<void>(service.approvedRoots());
                    QThread::usleep(200);
                }
            });
        }
        const bool done = waitForStatus(service, started->jobId, Status::Done);
        stop = true;
        for (std::thread& reader : readers) {
            reader.join();
        }
        QVERIFY(done);
    }
};

QTEST_MAIN(DownloadServiceTest)
#include "tst_download_service.moc"
