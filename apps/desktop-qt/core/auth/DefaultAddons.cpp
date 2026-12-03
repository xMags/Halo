#include "auth/DefaultAddons.h"

namespace halo::core {

QStringList defaultAddonUrls() {
    return {QStringLiteral("https://v3-cinemeta.strem.io/manifest.json"),
            QStringLiteral("https://opensubtitles-v3.strem.io/manifest.json"),
            QStringLiteral("https://tmdb.elfhosted.com/manifest.json")};
}

}  // namespace halo::core
