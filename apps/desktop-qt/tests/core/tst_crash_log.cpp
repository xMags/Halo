#include "diagnostics/CrashLog.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace halo::core;
using Qt::Literals::StringLiterals::operator""_s;

class CrashLogTest : public QObject {
    Q_OBJECT

private slots:
    void timestampsAreUtcCalendarDates() {
        const auto at = [](qint64 seconds) {
            return CrashLog::utcTimestamp(QDateTime::fromSecsSinceEpoch(seconds, QTimeZone::UTC));
        };
        QCOMPARE(at(0), u"1970-01-01T00:00:00Z"_s);
        QCOMPARE(at(951'782'400), u"2000-02-29T00:00:00Z"_s);
        QCOMPARE(at(1'700'000'000), u"2023-11-14T22:13:20Z"_s);
        QCOMPARE(at(1'735'689'599), u"2024-12-31T23:59:59Z"_s);
        QCOMPARE(at(1'735'689'600), u"2025-01-01T00:00:00Z"_s);
        QCOMPARE(at(4'107'542'400), u"2100-03-01T00:00:00Z"_s);
    }

    void eachRecordIsOneLineInAFolderItCreates() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const CrashLog log(dir.filePath(u"logs"_s));
        log.record(u"first"_s);
        log.record(u"second\r\nstill second"_s);
        QFile file(log.path());
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QList<QByteArray> lines = file.readAll().split('\n');
        // Two lines and the empty piece after the last newline.
        QCOMPARE(lines.size(), 3);
        QVERIFY(lines.at(0).endsWith("Z first"));
        QVERIFY(lines.at(1).endsWith("Z second  still second"));
    }

    void aFullLogMovesAsideAndStartsOver() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const CrashLog log(dir.path());
        QFile seed(log.path());
        QVERIFY(seed.open(QIODevice::WriteOnly));
        seed.write(QByteArray(CrashLog::kRotateAtBytes, 'x'));
        seed.close();
        log.record(u"fresh"_s);
        QFile fresh(log.path());
        QVERIFY(fresh.open(QIODevice::ReadOnly));
        QVERIFY(fresh.readAll().endsWith("Z fresh\n"));
        QCOMPARE(QFileInfo(log.oldPath()).size(), CrashLog::kRotateAtBytes);
    }

    void aLogThatCannotBeWrittenDoesNotThrow() {
        // The folder cannot exist: its parent is a file.
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile blocker(dir.filePath(u"file"_s));
        QVERIFY(blocker.open(QIODevice::WriteOnly));
        blocker.close();
        const CrashLog log(dir.filePath(u"file/logs"_s));
        log.record(u"nowhere"_s);
        QVERIFY(!QFileInfo::exists(log.path()));
    }
};

QTEST_MAIN(CrashLogTest)
#include "tst_crash_log.moc"
