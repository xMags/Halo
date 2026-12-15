#pragma once

#include <QString>
#include <QtGlobal>

#include <memory>

namespace halo::platform {

/// Keeps the display (and the machine) awake while a video is playing.
/// Windows holds it with `SetThreadExecutionState`, Linux through the
/// desktop's screen saver service; where there is neither, holding does
/// nothing and the system's own screen saver rules apply. `hold(true)` and `hold(false)`
/// may be repeated freely; the program ending releases it as well.
class SleepInhibitor {
public:
    virtual ~SleepInhibitor() = default;
    virtual void hold(bool awake) = 0;
};

/// The platform's inhibitor.
[[nodiscard]] std::unique_ptr<SleepInhibitor> createSleepInhibitor();

#ifdef Q_OS_LINUX
/// The Linux inhibitor, asking `service` (a bus name serving the screen
/// saver's interface at its usual path) rather than the desktop's own, so a
/// test can stand in for it.
[[nodiscard]] std::unique_ptr<SleepInhibitor> createScreenSaverInhibitor(const QString& service);
#endif

}  // namespace halo::platform
