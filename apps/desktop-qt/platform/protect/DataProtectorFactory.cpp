#include "protect/DataProtectorFactory.h"

#if defined(Q_OS_WIN) || defined(_WIN32)
#include "protect/DpapiProtector.h"
#else
#include "protect/KeyringProtector.h"
#include "secrets/SecretStore.h"

#include <QCoreApplication>
#endif

namespace halo::platform {

std::unique_ptr<core::downloads::DataProtector> createDataProtector() {
#if defined(Q_OS_WIN) || defined(_WIN32)
    return std::make_unique<DpapiProtector>();
#else
    // The Secret Service keeps each request; the vault file only names it.
    // Under the application's own name, so check runs keep theirs apart.
    return std::make_unique<KeyringProtector>(
        std::make_unique<core::KeychainSecretStore>(QCoreApplication::applicationName()));
#endif
}

}  // namespace halo::platform
