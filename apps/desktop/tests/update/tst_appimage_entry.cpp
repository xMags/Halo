#include "update/AppImageEntry.h"

#include <QByteArray>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

using halo::platform::AppImageEntryOutcome;
using halo::platform::AppImagePlace;
using halo::platform::desktopExecArgument;
using halo::platform::writeAppImageEntry;

namespace {

/// The entry the app installs (`assets/linux`), as the AppImage carries it.
const QByteArray kPackaged = "[Desktop Entry]\n"
                             "Type=Application\n"
                             "Name=Halo\n"
                             "Exec=halo\n"
                             "Icon=LastProjects.Halo\n"
                             "Categories=AudioVideo;Video;Player;\n";

bool writeFile(const QString& path, const QByteArray& bytes) {
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        return false;
    }
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

QByteArray readFile(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

/// An image's contents and a home, in one temporary folder.
struct Fixture {
    QTemporaryDir dir;
    AppImagePlace place;

    Fixture() {
        place.appImage = dir.filePath(QStringLiteral("Apps/Halo.AppImage"));
        place.appDir = dir.filePath(QStringLiteral("mount"));
        place.dataHome = dir.filePath(QStringLiteral("home/.local/share"));
        writeFile(place.appImage, "image");
        writeFile(place.appDir + QStringLiteral("/usr/share/applications/LastProjects.Halo.desktop"),
                  kPackaged);
        writeFile(place.appDir + QStringLiteral("/usr/share/icons/hicolor/48x48/apps/LastProjects.Halo.png"),
                  "icon48");
        writeFile(place.appDir + QStringLiteral("/usr/share/icons/hicolor/256x256/apps/LastProjects.Halo.png"),
                  "icon256");
    }

    [[nodiscard]] QString entry() const {
        return place.dataHome + QStringLiteral("/applications/LastProjects.Halo.desktop");
    }
    [[nodiscard]] QString icon(const QString& size) const {
        return place.dataHome + QStringLiteral("/icons/hicolor/%1/apps/LastProjects.Halo.png").arg(size);
    }
};

}  // namespace

class AppImageEntryTest final : public QObject {
    Q_OBJECT

private slots:
    void quotesWhatTheSpecificationReserves() {
        QCOMPARE(desktopExecArgument(QStringLiteral("/home/a/Halo.AppImage")),
                 QStringLiteral("\"/home/a/Halo.AppImage\""));
        QCOMPARE(desktopExecArgument(QStringLiteral("/home/a b/Halo.AppImage")),
                 QStringLiteral("\"/home/a b/Halo.AppImage\""));
        // Quote, dollar and backtick get one escaping backslash, which the
        // string rule then doubles; a backslash becomes four.
        QCOMPARE(desktopExecArgument(QStringLiteral("/x/\"$`\\")),
                 QStringLiteral("\"/x/\\\\\"\\\\$\\\\`\\\\\\\\\""));
        QCOMPARE(desktopExecArgument(QStringLiteral("/x/100%")), QStringLiteral("\"/x/100%%\""));
        QVERIFY(desktopExecArgument(QStringLiteral("/x/a\nb")).isEmpty());
        QVERIFY(desktopExecArgument(QString()).isEmpty());
    }

    void writesTheEntryAndIcons() {
        Fixture fixture;
        QVERIFY(fixture.dir.isValid());
        QCOMPARE(writeAppImageEntry(fixture.place), AppImageEntryOutcome::Written);
        const QByteArray entry = readFile(fixture.entry());
        const QByteArray path = fixture.place.appImage.toUtf8();
        QVERIFY(entry.contains("\nExec=\"" + path + "\"\n"));
        QVERIFY(entry.contains("\nTryExec=" + path + "\n"));
        QVERIFY(entry.contains("\nIcon=LastProjects.Halo\n"));
        QVERIFY(entry.contains("\nName=Halo\n"));
        QVERIFY(!entry.contains("Exec=halo"));
        QCOMPARE(readFile(fixture.icon(QStringLiteral("48x48"))), QByteArray("icon48"));
        QCOMPARE(readFile(fixture.icon(QStringLiteral("256x256"))), QByteArray("icon256"));
    }

    void leavesCurrentFilesAlone() {
        Fixture fixture;
        QCOMPARE(writeAppImageEntry(fixture.place), AppImageEntryOutcome::Written);
        const QDateTime written = QFileInfo(fixture.entry()).lastModified();
        QCOMPARE(writeAppImageEntry(fixture.place), AppImageEntryOutcome::Current);
        QCOMPARE(QFileInfo(fixture.entry()).lastModified(), written);
    }

    void followsAMovedAppImage() {
        Fixture fixture;
        QCOMPARE(writeAppImageEntry(fixture.place), AppImageEntryOutcome::Written);
        fixture.place.appImage = fixture.dir.filePath(QStringLiteral("Elsewhere/Halo.AppImage"));
        writeFile(fixture.place.appImage, "image");
        QCOMPARE(writeAppImageEntry(fixture.place), AppImageEntryOutcome::Written);
        QVERIFY(readFile(fixture.entry()).contains("Elsewhere/Halo.AppImage"));
        QVERIFY(!readFile(fixture.entry()).contains("Apps/Halo.AppImage"));
    }

    void yieldsToAnotherToolsEntry() {
        Fixture fixture;
        QCOMPARE(writeAppImageEntry(fixture.place), AppImageEntryOutcome::Written);
        writeFile(fixture.place.dataHome + QStringLiteral("/applications/appimagekit_0123-Halo.desktop"),
                  "[Desktop Entry]\nName=Halo\nExec=" + fixture.place.appImage.toUtf8() + " %U\n");
        QCOMPARE(writeAppImageEntry(fixture.place), AppImageEntryOutcome::IntegratedElsewhere);
        QVERIFY(!QFile::exists(fixture.entry()));
    }

    void anotherAppImagesEntryIsNotOurs() {
        Fixture fixture;
        writeFile(fixture.place.dataHome + QStringLiteral("/applications/other.desktop"),
                  "[Desktop Entry]\nName=Other\nExec=/opt/Other.AppImage\n");
        QCOMPARE(writeAppImageEntry(fixture.place), AppImageEntryOutcome::Written);
    }

    void refusesAnImageWithoutAnEntry() {
        Fixture fixture;
        QVERIFY(QFile::remove(fixture.place.appDir +
                              QStringLiteral("/usr/share/applications/LastProjects.Halo.desktop")));
        QCOMPARE(writeAppImageEntry(fixture.place), AppImageEntryOutcome::Failed);
        QVERIFY(!QFile::exists(fixture.entry()));
    }

    void refusesAnEntryStartingSomethingElse() {
        Fixture fixture;
        writeFile(fixture.place.appDir + QStringLiteral("/usr/share/applications/LastProjects.Halo.desktop"),
                  "[Desktop Entry]\nName=Halo\nExec=/usr/bin/other\n");
        QCOMPARE(writeAppImageEntry(fixture.place), AppImageEntryOutcome::Failed);
    }
};

QTEST_GUILESS_MAIN(AppImageEntryTest)
#include "tst_appimage_entry.moc"
