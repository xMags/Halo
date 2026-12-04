#include "window/InitialWindowSize.h"

#include <QSize>
#include <QTest>

using halo::app::initialWindowSize;
using halo::app::kDefaultWindowSize;
using halo::app::kMinimumWindowSize;

class InitialWindowSizeTest : public QObject {
    Q_OBJECT

private slots:
    void opensAtTheDefaultUntilResized() {
        QCOMPARE(initialWindowSize({}, {2560, 1400}), kDefaultWindowSize);
    }

    void opensAtTheSizeThePersonChose() {
        QCOMPARE(initialWindowSize({1500, 950}, {2560, 1400}), QSize(1500, 950));
    }

    void fitsTheScreenItOpensOn() {
        QCOMPARE(initialWindowSize({}, {1280, 680}), QSize(1280, 680));
        QCOMPARE(initialWindowSize({3000, 900}, {1920, 1040}), QSize(1920, 900));
    }

    void neverOpensBelowTheMinimum() {
        QCOMPARE(initialWindowSize({}, {500, 300}), kMinimumWindowSize);
    }

    void withoutAScreenKeepsTheChoice() {
        QCOMPARE(initialWindowSize({}, {}), kDefaultWindowSize);
        QCOMPARE(initialWindowSize({3000, 2000}, {}), QSize(3000, 2000));
    }
};

QTEST_APPLESS_MAIN(InitialWindowSizeTest)
#include "tst_initial_window_size.moc"
