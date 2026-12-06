#include <QFile>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>

using Qt::Literals::StringLiterals::operator""_s;

// A real fault in another process leaves one line in the crash log, written
// by the exception filter without the heap.
class CrashRecorderTest : public QObject {
    Q_OBJECT

private slots:
    void aFaultLeavesOneLineInTheLog() {
#ifndef Q_OS_WIN
        QSKIP("the exception filter is Windows'");
#else
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString log = dir.filePath(u"crash.log"_s);
        QFile earlier(log);
        QVERIFY(earlier.open(QIODevice::WriteOnly));
        earlier.write("2026-01-01T00:00:00Z an earlier line\n");
        earlier.close();

        QProcess probe;
        probe.start(QStringLiteral(HALO_CRASH_PROBE), {log});
        QVERIFY(probe.waitForFinished(20000));
        QCOMPARE(probe.exitStatus(), QProcess::CrashExit);

        QFile file(log);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QList<QByteArray> lines = file.readAll().split('\n');
        QCOMPARE(lines.size(), 3);
        QCOMPARE(lines.at(0), QByteArray("2026-01-01T00:00:00Z an earlier line"));
        QVERIFY(lines.at(2).isEmpty());
        // A time, the access violation, where it happened and the stack.
        static const QRegularExpression shape(
            uR"(^\d{4}-\d\d-\d\dT\d\d:\d\d:\d\dZ unhandled exception 0xc0000005 at crash_probe\.exe\+0x[0-9a-f]+; stack .+ < .+$)"_s);
        QVERIFY2(shape.match(QString::fromUtf8(lines.at(1))).hasMatch(), lines.at(1).constData());
#endif
    }
};

QTEST_GUILESS_MAIN(CrashRecorderTest)
#include "tst_crash_recorder.moc"
