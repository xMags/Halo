// A process that installs the crash recorder and then faults, for the crash
// recorder test. Argument: the crash log to append to.
#include "process/ProcessHardening.h"

#include <QCoreApplication>
#include <QString>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

/// A write through a null pointer the compiler cannot prove null.
void fault(int* volatile target) {
    *target = 1;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        return 2;
    }
#ifdef Q_OS_WIN
    // No "stopped working" dialog on the desktop of whoever runs the checks.
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
#endif
    halo::platform::installCrashRecorder([](const QString&) {}, QString::fromLocal8Bit(argv[1]));
    fault(nullptr);
    return 0;
}
