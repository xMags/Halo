#include "update/LinkScheme.h"

namespace halo::platform {

QString userLinkHandlers() {
    return {};
}

void registerLinkScheme(const QString& /*executable*/, const QString& /*handlers*/) {}

void removeLinkScheme(const QString& /*handlers*/) {}

}  // namespace halo::platform
