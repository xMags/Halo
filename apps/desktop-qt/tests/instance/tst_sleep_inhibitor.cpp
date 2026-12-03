#include "process/SleepInhibitor.h"

#include <QTest>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

using namespace halo::platform;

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
