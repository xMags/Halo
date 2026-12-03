#include "protect/DataProtectorFactory.h"

#if defined(Q_OS_WIN) || defined(_WIN32)
#include "protect/DpapiProtector.h"
#endif

namespace halo::platform {

std::unique_ptr<core::downloads::DataProtector> createDataProtector() {
#if defined(Q_OS_WIN) || defined(_WIN32)
    return std::make_unique<DpapiProtector>();
#else
    return nullptr;
#endif
}

}  // namespace halo::platform
