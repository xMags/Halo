#include "update/AppImageEntry.h"

#include <QByteArray>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStringList>

namespace halo::platform {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

Q_LOGGING_CATEGORY(lcAppImage, "halo.update")

/// The id the app gives its windows (`main.cpp`), so the desktop matches the
/// entry to them: its icon in the dock, its download progress.
const QString kEntryId = u"LastProjects.Halo"_s;
/// The program the packaged entry starts, which this one replaces with the
/// AppImage.
const QString kPackagedProgram = u"halo"_s;

/// A desktop entry string value: backslashes doubled. Line breaks never get
/// here (`desktopExecArgument` refuses them first).
QString escapeString(const QString& value) {
    QString escaped = value;
    escaped.replace(u'\\', u"\\\\"_s);
    return escaped;
}

std::optional<QByteArray> readFile(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    return file.readAll();
}

/// Writes `bytes` to `path` unless it already holds them, in one step a crash
/// cannot leave half done. Nullopt on failure; else whether it wrote.
std::optional<bool> writeIfChanged(const QString& path, const QByteArray& bytes) {
    if (readFile(path) == bytes) {
        return false;
    }
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        qCWarning(lcAppImage).noquote() << "could not make the folder for" << path;
        return std::nullopt;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        qCWarning(lcAppImage).noquote() << "could not write" << path << file.errorString();
        return std::nullopt;
    }
    return true;
}

/// The packaged entry, with its program replaced by the AppImage and a
/// `TryExec` that hides it once the file is gone.
std::optional<QByteArray> entryFor(const QByteArray& packaged, const QString& exec,
                                   const QString& appImage) {
    QStringList lines;
    bool inMain = false;
    bool rewrote = false;
    for (const QString& line : QString::fromUtf8(packaged).split(u'\n')) {
        const QString trimmed = line.trimmed();
        if (trimmed.startsWith(u'[')) {
            inMain = trimmed == u"[Desktop Entry]"_s;
            lines.append(line);
            continue;
        }
        if (trimmed.startsWith(u"TryExec="_s)) {
            continue;
        }
        if (trimmed.startsWith(u"Exec="_s)) {
            const QString command = trimmed.mid(5);
            if (command != kPackagedProgram && !command.startsWith(kPackagedProgram + u' ')) {
                // Not ours to change: an entry starting something else.
                return std::nullopt;
            }
            lines.append(u"Exec="_s + exec + command.mid(kPackagedProgram.size()));
            if (inMain) {
                lines.append(u"TryExec="_s + escapeString(appImage));
                rewrote = true;
            }
            continue;
        }
        lines.append(line);
    }
    if (!rewrote) {
        return std::nullopt;
    }
    return lines.join(u'\n').toUtf8();
}

/// Another tool's entry in `applications` that starts `appImage`.
bool integratedElsewhere(const QString& applications, const QString& appImage) {
    QDirIterator entries(applications, {u"*.desktop"_s}, QDir::Files);
    while (entries.hasNext()) {
        const QFileInfo entry = entries.nextFileInfo();
        if (entry.completeBaseName() == kEntryId) {
            continue;
        }
        const std::optional<QByteArray> text = readFile(entry.filePath());
        if (!text) {
            continue;
        }
        for (const QByteArray& line : text->split('\n')) {
            if (line.trimmed().startsWith("Exec=") && line.contains(appImage.toUtf8())) {
                return true;
            }
        }
    }
    return false;
}

}  // namespace

std::optional<AppImagePlace> runningAppImage() {
#ifdef Q_OS_LINUX
    const QString appImage = qEnvironmentVariable("APPIMAGE");
    const QString appDir = qEnvironmentVariable("APPDIR");
    if (appImage.isEmpty() || appDir.isEmpty() || !QFileInfo(appImage).isAbsolute() ||
        !QFileInfo(appImage).isFile() || !QFileInfo(appDir).isDir()) {
        return std::nullopt;
    }
    const QString dataHome = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (dataHome.isEmpty()) {
        return std::nullopt;
    }
    return AppImagePlace{appImage, appDir, dataHome};
#else
    return std::nullopt;
#endif
}

QString desktopExecArgument(const QString& path) {
    if (path.isEmpty() || path.contains(u'\n') || path.contains(u'\r')) {
        return {};
    }
    // The quoting rule first: these four need a backslash inside quotes.
    QString quoted;
    quoted.reserve(path.size() + 8);
    for (const QChar c : path) {
        if (c == u'"' || c == u'`' || c == u'$' || c == u'\\') {
            quoted.append(u'\\');
        }
        quoted.append(c);
    }
    // Then the string rule, which readers undo first, and field codes.
    quoted = escapeString(quoted);
    quoted.replace(u'%', u"%%"_s);
    return u'"' + quoted + u'"';
}

AppImageEntryOutcome writeAppImageEntry(const AppImagePlace& place) {
    const QString exec = desktopExecArgument(place.appImage);
    if (exec.isEmpty()) {
        qCWarning(lcAppImage).noquote() << "no menu entry can start" << place.appImage;
        return AppImageEntryOutcome::Failed;
    }
    const QDir appDir(place.appDir);
    const QString applications = QDir(place.dataHome).filePath(u"applications"_s);
    const QString entryPath = QDir(applications).filePath(kEntryId + u".desktop"_s);

    if (integratedElsewhere(applications, place.appImage)) {
        // One entry in the menu, not two: an earlier one of ours goes.
        if (QFile::exists(entryPath) && !QFile::remove(entryPath)) {
            qCWarning(lcAppImage).noquote() << "could not remove" << entryPath;
        }
        return AppImageEntryOutcome::IntegratedElsewhere;
    }

    std::optional<QByteArray> packaged =
        readFile(appDir.filePath(u"usr/share/applications/"_s + kEntryId + u".desktop"_s));
    if (!packaged) {
        packaged = readFile(appDir.filePath(kEntryId + u".desktop"_s));
    }
    const std::optional<QByteArray> entry =
        packaged ? entryFor(*packaged, exec, place.appImage) : std::nullopt;
    if (!entry) {
        qCWarning(lcAppImage) << "the AppImage holds no usable menu entry";
        return AppImageEntryOutcome::Failed;
    }

    // The icons first, so the entry shows with its icon from the start.
    bool wrote = false;
    const QString icons = appDir.filePath(u"usr/share/icons/hicolor"_s);
    QDirIterator found(icons, {kEntryId + u".png"_s, kEntryId + u".svg"_s}, QDir::Files,
                       QDirIterator::Subdirectories);
    while (found.hasNext()) {
        const QString source = found.next();
        const std::optional<QByteArray> bytes = readFile(source);
        if (!bytes) {
            continue;
        }
        const QString target = QDir(place.dataHome)
                                   .filePath(u"icons/hicolor/"_s + QDir(icons).relativeFilePath(source));
        const std::optional<bool> written = writeIfChanged(target, *bytes);
        if (!written) {
            return AppImageEntryOutcome::Failed;
        }
        wrote = wrote || *written;
    }

    const std::optional<bool> written = writeIfChanged(entryPath, *entry);
    if (!written) {
        return AppImageEntryOutcome::Failed;
    }
    wrote = wrote || *written;
    return wrote ? AppImageEntryOutcome::Written : AppImageEntryOutcome::Current;
}

}  // namespace halo::platform
