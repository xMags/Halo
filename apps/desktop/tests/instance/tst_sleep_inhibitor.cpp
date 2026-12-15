#include "process/SleepInhibitor.h"

#include <QTest>

#ifdef Q_OS_WIN
#include <windows.h>
#elif defined(Q_OS_LINUX)
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QObject>
#include <QSet>
#include <QString>
#endif

using namespace halo::platform;
using Qt::Literals::StringLiterals::operator""_s;

#ifdef Q_OS_LINUX
/// A stand-in for the desktop's screen saver service: it hands out cookies
/// and keeps the ones not yet given back.
class FakeScreenSaver : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.ScreenSaver")

public:
    QSet<uint> held;
    int inhibits = 0;

public slots:
    uint Inhibit(const QString& /*application*/, const QString& /*reason*/) {
        ++inhibits;
        held.insert(++last_);
        return last_;
    }
    void UnInhibit(uint cookie) { held.remove(cookie); }

private:
    uint last_ = 0;
};
#endif

class SleepInhibitorTest : public QObject {
    Q_OBJECT

private slots:
#ifdef Q_OS_WIN
    // `SetThreadExecutionState` answers with the state it replaces, which is
    // how the request is seen: it is held by this thread until withdrawn.
    void holdingKeepsTheDisplayAwakeUntilReleased() {
        const auto inhibitor = createSleepInhibitor();
        inhibitor->hold(true);
        EXECUTION_STATE seen = SetThreadExecutionState(ES_CONTINUOUS);
        QVERIFY((seen & ES_DISPLAY_REQUIRED) != 0);
        QVERIFY((seen & ES_SYSTEM_REQUIRED) != 0);
        // That call withdrew it; holding again and releasing through the inhibitor leaves nothing.
        inhibitor->hold(false);
        inhibitor->hold(true);
        inhibitor->hold(false);
        seen = SetThreadExecutionState(ES_CONTINUOUS);
        QVERIFY((seen & ES_DISPLAY_REQUIRED) == 0);
    }

    void aReleaseOnDestructionLeavesNothingHeld() {
        {
            const auto inhibitor = createSleepInhibitor();
            inhibitor->hold(true);
        }
        const EXECUTION_STATE seen = SetThreadExecutionState(ES_CONTINUOUS);
        QVERIFY((seen & ES_DISPLAY_REQUIRED) == 0);
    }
#elif defined(Q_OS_LINUX)
    void initTestCase() {
        auto bus = QDBusConnection::sessionBus();
        if (!bus.isConnected()) {
            QSKIP("No session bus to stand a screen saver up on.");
        }
        // A name of this run's own, so the desktop's service is never asked.
        service_ = u"org.halo.test.ScreenSaver.p"_s + QString::number(QCoreApplication::applicationPid());
        QVERIFY(bus.registerObject(u"/org/freedesktop/ScreenSaver"_s, &fake_,
                                   QDBusConnection::ExportAllSlots));
        QVERIFY(bus.registerService(service_));
    }

    void cleanupTestCase() {
        auto bus = QDBusConnection::sessionBus();
        bus.unregisterObject(u"/org/freedesktop/ScreenSaver"_s);
        static_cast<void>(bus.unregisterService(service_));
    }

    void init() {
        fake_.held.clear();
        fake_.inhibits = 0;
    }

    void holdingInhibitsUntilReleased() {
        const auto inhibitor = createScreenSaverInhibitor(service_);
        inhibitor->hold(true);
        QTRY_COMPARE(fake_.held.size(), 1);
        inhibitor->hold(false);
        QTRY_COMPARE(fake_.held.size(), 0);
    }

    // Released before the service answered: the hold is withdrawn once its
    // cookie arrives, and nothing is left held.
    void aReleaseBeforeTheAnswerLeavesNothingHeld() {
        const auto inhibitor = createScreenSaverInhibitor(service_);
        inhibitor->hold(true);
        inhibitor->hold(false);
        QTRY_COMPARE(fake_.inhibits, 1);
        QTRY_COMPARE(fake_.held.size(), 0);
        QTest::qWait(100);
        QCOMPARE(fake_.held.size(), 0);
    }

    void holdingTwiceAsksOnce() {
        const auto inhibitor = createScreenSaverInhibitor(service_);
        inhibitor->hold(true);
        inhibitor->hold(true);
        QTRY_COMPARE(fake_.held.size(), 1);
        inhibitor->hold(true);
        QTest::qWait(100);
        QCOMPARE(fake_.inhibits, 1);
    }

    void aReleaseOnDestructionLeavesNothingHeld() {
        {
            const auto inhibitor = createScreenSaverInhibitor(service_);
            inhibitor->hold(true);
            QTRY_COMPARE(fake_.held.size(), 1);
        }
        QTRY_COMPARE(fake_.held.size(), 0);
    }

    void withoutTheServiceHoldingDoesNothing() {
        const auto inhibitor = createScreenSaverInhibitor(u"org.halo.test.Nobody"_s);
        inhibitor->hold(true);
        inhibitor->hold(false);
        QTest::qWait(100);
        QCOMPARE(fake_.inhibits, 0);
    }

private:
    FakeScreenSaver fake_;
    QString service_;
#else
    void holdingDoesNothingWhereThereIsNoInhibitor() {
        const auto inhibitor = createSleepInhibitor();
        inhibitor->hold(true);
        inhibitor->hold(false);
        QVERIFY(true);
    }
#endif
};

QTEST_MAIN(SleepInhibitorTest)
#include "tst_sleep_inhibitor.moc"
