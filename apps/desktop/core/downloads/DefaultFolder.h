#pragma once

#include <QString>
#include <QStringList>

namespace halo::core::downloads {

/// Where downloads go when the person has not chosen a folder: the Videos
/// folder plus `appFolder`, unless Videos lies inside a folder a cloud service
/// syncs (videos are large and would quietly upload), then the profile folder
/// plus `profileFolder`. Empty when neither known folder is usable.
[[nodiscard]] QString chooseDefaultFolder(const QString& videos, const QString& home,
                                          const QStringList& cloudRoots, const QString& appFolder,
                                          const QString& profileFolder);

/// The folders OneDrive syncs for this user, from the variables it sets.
[[nodiscard]] QStringList cloudRootsFromEnvironment();

}  // namespace halo::core::downloads
