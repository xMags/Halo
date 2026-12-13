#include "process/SleepInhibitor.h"

#include <QtGlobal>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace halo::platform {

namespace {

#ifdef Q_OS_WIN

/// `ES_CONTINUOUS` keeps the request until it is withdrawn or the thread
/// ends, so it is made and withdrawn by the same (GUI) thread.
class WindowsSleepInhibitor final : public SleepInhibitor {
public:
    ~WindowsSleepInhibitor() override { hold(false); }

    void hold(bool awake) override {
        if (awake == held_) {
            return;
        }
        held_ = awake;
        SetThreadExecutionState(awake ? (ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED)
                                      : ES_CONTINUOUS);
    }

private:
    bool held_ = false;
};

#else

class NoSleepInhibitor final : public SleepInhibitor {
public:
    void hold(bool) override {}
};

#endif

}  // namespace

std::unique_ptr<SleepInhibitor> createSleepInhibitor() {
#ifdef Q_OS_WIN
    return std::make_unique<WindowsSleepInhibitor>();
#else
    return std::make_unique<NoSleepInhibitor>();
#endif
}

}  // namespace halo::platform
