#include "diagnostics/CrashLog.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include <functional>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#else
#include <cstdio>
#endif

namespace {

/// Appends `line` through a handle opened before `rotate` runs and kept
/// across it, as the crash filter keeps the log open for the whole run
/// (append-only, sharing read, write and delete).
bool appendThroughHeldHandle(const QString& path, const std::function<void()>& rotate,
                             const QByteArray& line) {
#ifdef Q_OS_WIN
    const QString native = QDir::toNativeSeparators(path);
    const HANDLE file = CreateFileW(reinterpret_cast<LPCWSTR>(native.utf16()), FILE_APPEND_DATA,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                    nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    rotate();
    DWORD written = 0;
    const bool ok = WriteFile(file, line.constData(), static_cast<DWORD>(line.size()), &written,
                              nullptr) != FALSE &&
                    written == static_cast<DWORD>(line.size());
    CloseHandle(file);
    return ok;
#else
    std::FILE* const file = std::fopen(QFile::encodeName(path).constData(), "ab");
    if (file == nullptr) {
        return false;
    }
    rotate();
    const bool ok = std::fputs(line.constData(), file) >= 0;
    std::fclose(file);
    return ok;
#endif
}

}  // namespace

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

    // The crash filter keeps the log open for the whole run, appending: its
    // lines go on landing in the log after it turns over.
    void aLogHeldOpenForAppendingKeepsItsLinesAfterTurningOver() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const CrashLog log(dir.path());
        QFile seed(log.path());
        QVERIFY(seed.open(QIODevice::WriteOnly));
        seed.write(QByteArray(CrashLog::kRotateAtBytes, 'x'));
        seed.close();
        QVERIFY(appendThroughHeldHandle(
            log.path(), [&log] { log.record(u"fresh"_s); }, "from the filter\n"));
        QFile fresh(log.path());
        QVERIFY(fresh.open(QIODevice::ReadOnly));
        const QByteArray text = fresh.readAll();
        QVERIFY(text.contains("Z fresh\n"));
        QVERIFY(text.endsWith("from the filter\n"));
        QVERIFY(!text.contains('x'));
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
