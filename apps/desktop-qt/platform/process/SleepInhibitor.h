#pragma once

#include <memory>

namespace halo::platform {

/// Keeps the display (and the machine) awake while a video is playing.
/// Windows holds it with `SetThreadExecutionState`; where there is no
/// implementation (Linux has no one here yet) holding does nothing and the
/// system's own screen saver rules apply. `hold(true)` and `hold(false)`
/// may be repeated freely; the program ending releases it as well.
class SleepInhibitor {
public:
    virtual ~SleepInhibitor() = default;
    virtual void hold(bool awake) = 0;
};

/// The platform's inhibitor.
[[nodiscard]] std::unique_ptr<SleepInhibitor> createSleepInhibitor();

}  // namespace halo::platform
