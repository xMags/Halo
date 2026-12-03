#include "downloads/DefaultFolder.h"

#include "downloads/Containment.h"

#include <QDir>

namespace halo::core::downloads {

QString chooseDefaultFolder(const QString& videos, const QString& home,
                            const QStringList& cloudRoots, const QString& appFolder,
                            const QString& profileFolder) {
    const auto inProfile = [&]() -> QString {
        return QDir::isAbsolutePath(home) ? QDir(home).filePath(profileFolder) : QString();
    };
    if (!QDir::isAbsolutePath(videos)) {
        return inProfile();
    }
    if (isWithinApprovedRoot(videos, cloudRoots)) {
        return inProfile();
    }
    return QDir(videos).filePath(appFolder);
}

QStringList cloudRootsFromEnvironment() {
    QStringList roots;
    for (const char* name : {"OneDrive", "OneDriveConsumer", "OneDriveCommercial"}) {
        const QString value = qEnvironmentVariable(name);
        if (QDir::isAbsolutePath(value) && !roots.contains(value)) {
            roots.append(value);
        }
    }
    return roots;
}

}  // namespace halo::core::downloads
