#include "update/OldAppData.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QSet>

#include <utility>

namespace halo::platform {

namespace {

Q_LOGGING_CATEGORY(lcOldData, "halo.update.oldapp")

const QString kIndexFile = QStringLiteral("downloads-index.json");
const QString kConfigFile = QStringLiteral("downloads-config.json");

/// A name the old app would have written: one path component, nothing that
/// climbs out of the folder.
bool isPlainFileName(const QString& name) {
    return !name.isEmpty() && name != QLatin1StringView(".") && name != QLatin1StringView("..") &&
           !name.contains(u'/') && !name.contains(u'\\') && !name.contains(u':');
}

/// The files one download owns, as the old app named them: the video, its
/// `.part` and the part's `.segments` table (and that table's `.tmp`), the
/// subtitle, and the logo and art beside the video (each with its `.tmp`).
void addDownloadFiles(const QJsonObject& entry, QStringList& files) {
    const QString root = entry.value(QLatin1StringView("root_path")).toString();
    const QString fileName = entry.value(QLatin1StringView("file_name")).toString();
    if (root.isEmpty() || QDir::isRelativePath(root) || !isPlainFileName(fileName)) {
        return;
    }
    const QDir folder(root);
    const QString video = folder.filePath(fileName);
    const QString part = video + QLatin1StringView(".part");
    const QString table = part + QLatin1StringView(".segments");
    files << video << part << table << table + QLatin1StringView(".tmp");

    const QString subtitle = entry.value(QLatin1StringView("subtitle_file_name")).toString();
    if (isPlainFileName(subtitle)) {
        files << folder.filePath(subtitle);
    }
    const QString stem = QFileInfo(fileName).completeBaseName();
    if (!stem.isEmpty()) {
        for (const QLatin1StringView suffix :
             {QLatin1StringView("-clearlogo.png"), QLatin1StringView("-fanart.jpg")}) {
            const QString sidecar = folder.filePath(stem + suffix);
            files << sidecar << sidecar + QLatin1StringView(".tmp");
        }
    }
}

QByteArray readFile(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return file.readAll();
}

/// Removes the folder at `path` when it is empty, and nothing above it.
void removeIfEmpty(const QString& path) {
    QDir dir(path);
    if (!dir.exists() ||
        !dir.isEmpty(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System | QDir::Hidden)) {
        return;
    }
    const QString name = dir.dirName();
    if (dir.cdUp()) {
        dir.rmdir(name);
    }
}

}  // namespace

QStringList oldDownloadFiles(const QByteArray& index) {
    const QJsonArray entries =
        QJsonDocument::fromJson(index).object().value(QLatin1StringView("entries")).toArray();
    QStringList files;
    for (const QJsonValue& value : entries) {
        const QJsonObject entry = value.toObject();
        addDownloadFiles(entry, files);
        // A download being replaced keeps the files it replaces until then.
        addDownloadFiles(entry.value(QLatin1StringView("replacement")).toObject(), files);
    }
    files.removeDuplicates();
    return files;
}

QStringList oldDownloadFolders(const QByteArray& config) {
    const QJsonObject object = QJsonDocument::fromJson(config).object();
    QStringList folders;
    const QString chosen = object.value(QLatin1StringView("directory")).toString();
    if (!chosen.isEmpty()) {
        folders << chosen;
    }
    for (const QJsonValue& root : object.value(QLatin1StringView("approved_roots")).toArray()) {
        folders << root.toString();
    }
    folders.removeIf(
        [](const QString& folder) { return folder.isEmpty() || QDir::isRelativePath(folder); });
    folders.removeDuplicates();
    return folders;
}

OldAppCleanup removeOldAppData(const OldAppLocations& locations) {
    OldAppCleanup result;
    QStringList files;
    QStringList folders;
    for (const QString& data : locations.dataFolders) {
        const QDir dir(data);
        files << oldDownloadFiles(readFile(dir.filePath(kIndexFile)));
        folders << oldDownloadFolders(readFile(dir.filePath(kConfigFile)));
    }
    files.removeDuplicates();

    QSet<QString> holders;
    for (const QString& path : std::as_const(files)) {
        const QFileInfo info(path);
        // Only files: a folder (or anything else) under an indexed name is
        // not the old app's.
        if (!info.exists() && !info.isSymLink()) {
            continue;
        }
        holders.insert(info.absolutePath());
        if (!info.isFile() && !info.isSymLink()) {
            continue;
        }
        if (QFile::remove(path)) {
            ++result.filesRemoved;
        } else {
            ++result.filesLeft;
            qCWarning(lcOldData).noquote() << "could not remove" << QDir::toNativeSeparators(path);
        }
    }

    // A title's own folder first, then the download folders that held them.
    for (const QString& holder : std::as_const(holders)) {
        removeIfEmpty(holder);
    }
    for (const QString& folder : folders + locations.defaultDownloadFolders) {
        removeIfEmpty(folder);
    }

    // The index is what names the downloads: while one of them is still
    // there, the folders that hold it stay for the next run.
    if (result.filesLeft > 0) {
        return result;
    }
    for (const QString& data : locations.dataFolders) {
        QDir dir(data);
        if (dir.exists() && !dir.removeRecursively()) {
            qCWarning(lcOldData).noquote()
                << "could not remove all of" << QDir::toNativeSeparators(data);
        }
    }
    return result;
}

}  // namespace halo::platform
