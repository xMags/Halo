#include "TestHttpSource.h"
#include "downloads/DownloadEngine.h"

#include <QCryptographicHash>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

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

QByteArray sha256Of(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(&file);
    return hash.result();
}

}  // namespace

/// A download whose process is killed outright, then resumed by a new one.
class DownloadKillTest : public QObject {
    Q_OBJECT

private:
    QTemporaryDir dir_;
    MarkerProtector protector_;

    void killAndResume(int connections, const QString& name) {
        TestHttpSource source;
        QVERIFY(source.listen());
        source.body = pattern(3'000'000);
        source.chunk = 20'000;
        source.tickMs = 4;
        const QString data = dir_.filePath(name + u"-data"_s);
        const QString files = dir_.filePath(name + u"-files"_s);

        QProcess probe;
        probe.setProgram(QStringLiteral(HALO_DOWNLOAD_PROBE));
        probe.setArguments({data, files, source.url(), QString::number(connections)});
        probe.setProcessChannelMode(QProcess::SeparateChannels);
        probe.start();
        QVERIFY(probe.waitForStarted(10000));
        // Let it get well into the file, then end the process without warning.
        quint64 seen = 0;
        QVERIFY(QTest::qWaitFor(
            [&] {
                const QList<QByteArray> lines = probe.readAllStandardOutput().split('\n');
                for (const QByteArray& line : lines) {
                    if (line.startsWith("progress ")) {
                        seen = std::max<quint64>(seen, line.mid(9).toULongLong());
                    }
                }
                return seen > 900'000;
            },
            20000));
        probe.kill();
        QVERIFY(probe.waitForFinished(10000));

        DownloadEngine::Options options;
        options.dataDir = data;
        options.downloadRoot = files;
        options.protector = &protector_;
        options.account = u"account-one"_s;
        options.spaceReserve = 1024;
        options.durableMs = 50;
        options.maxConnections = connections;
        options.minSplitBytes = 200'000;
        options.rampInterval = std::chrono::milliseconds(15);
        DownloadEngine engine(options);
        const QList<Record> listed = engine.list(u"account-one"_s);
        QCOMPARE(listed.size(), 1);
        const QString jobId = listed.first().jobId;
        QVERIFY(QTest::qWaitFor(
            [&] {
                const auto record = engine.find(jobId);
                return record.has_value() && record->status == Status::Done;
            },
            20000));
        const Record done = *engine.find(jobId);
        QCOMPARE(sha256Of(done.target()),
                 QCryptographicHash::hash(source.body, QCryptographicHash::Sha256));
        // It did not start the file over: the second run asked for what was missing.
        bool resumed = false;
        for (const auto& request : source.seen) {
            resumed = resumed || request.range.mid(6).split('-').value(0).toLongLong() > 0;
        }
        QVERIFY2(resumed, "the relaunched download started from byte 0");
    }

private slots:
    void initTestCase() { QVERIFY(dir_.isValid()); }

    void aSingleConnectionDownloadResumesAfterTheProcessIsKilled() {
        killAndResume(1, u"single"_s);
    }

    void aSegmentedDownloadResumesAfterTheProcessIsKilled() { killAndResume(4, u"segmented"_s); }
};

QTEST_MAIN(DownloadKillTest)
#include "tst_download_kill.moc"
