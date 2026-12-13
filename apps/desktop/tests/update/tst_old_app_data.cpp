#include "update/OldAppData.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

using halo::platform::OldAppLocations;
using halo::platform::oldDownloadFiles;
using halo::platform::oldDownloadFolders;
using halo::platform::removeOldAppData;

namespace {

QJsonObject download(const QString& root, const QString& fileName, const QString& subtitle = {}) {
    QJsonObject entry{{QStringLiteral("root_path"), root},
                      {QStringLiteral("file_name"), fileName},
                      {QStringLiteral("status"), QStringLiteral("completed")}};
    entry.insert(QStringLiteral("subtitle_file_name"),
                 subtitle.isEmpty() ? QJsonValue() : QJsonValue(subtitle));
    return entry;
}

QByteArray indexOf(const QJsonArray& entries) {
    return QJsonDocument(
               QJsonObject{{QStringLiteral("version"), 1}, {QStringLiteral("entries"), entries}})
        .toJson();
}

void write(const QString& path, const QByteArray& bytes = "x") {
    QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(bytes);
}

}  // namespace

// The retired app's downloads are removed by what its own index names, and
// nothing else in a download folder is touched.
class OldAppDataTest : public QObject {
    Q_OBJECT

private slots:
    void everyFileOfADownloadIsNamed() {
        const QString root = QDir(QDir::tempPath()).filePath(QStringLiteral("Videos/Halo/Loki"));
        const QStringList files =
            oldDownloadFiles(indexOf({download(root, QStringLiteral("Loki.S01E01-ab-cd.mkv"),
                                               QStringLiteral("Loki.S01E01-ab-cd.eng.srt"))}));
        const QDir dir(root);
        for (const char* name :
             {"Loki.S01E01-ab-cd.mkv", "Loki.S01E01-ab-cd.mkv.part",
              "Loki.S01E01-ab-cd.mkv.part.segments", "Loki.S01E01-ab-cd.mkv.part.segments.tmp",
              "Loki.S01E01-ab-cd.eng.srt", "Loki.S01E01-ab-cd-clearlogo.png",
              "Loki.S01E01-ab-cd-clearlogo.png.tmp", "Loki.S01E01-ab-cd-fanart.jpg",
              "Loki.S01E01-ab-cd-fanart.jpg.tmp"}) {
            QVERIFY2(files.contains(dir.filePath(QString::fromLatin1(name))), name);
        }
        QCOMPARE(files.size(), 9);
    }

    void aReplacedDownloadsFilesAreNamedToo() {
        const QString root = QDir(QDir::tempPath()).filePath(QStringLiteral("Videos/Halo"));
        QJsonObject entry = download(root, QStringLiteral("new.mkv"));
        entry.insert(QStringLiteral("replacement"), download(root, QStringLiteral("old.mkv")));
        const QStringList files = oldDownloadFiles(indexOf({entry}));
        QVERIFY(files.contains(QDir(root).filePath(QStringLiteral("old.mkv"))));
        QVERIFY(files.contains(QDir(root).filePath(QStringLiteral("new.mkv"))));
    }

    void entriesThatCouldNameOtherFilesAreSkipped() {
        const QString root = QDir(QDir::tempPath()).filePath(QStringLiteral("Videos/Halo"));
        const QStringList files = oldDownloadFiles(indexOf({
            download(QStringLiteral("relative/folder"), QStringLiteral("a.mkv")),
            download(root, QStringLiteral("../escape.mkv")),
            download(root, QStringLiteral("sub/inner.mkv")),
            download(root, QStringLiteral("..")),
            download(root, QString()),
        }));
        QVERIFY2(files.isEmpty(), qPrintable(files.join(u'\n')));
        QVERIFY(oldDownloadFiles("not json").isEmpty());
    }

    void theConfiguredFoldersAreRead() {
        const QString chosen = QDir(QDir::tempPath()).filePath(QStringLiteral("Movies"));
        const QString earlier = QDir(QDir::tempPath()).filePath(QStringLiteral("Videos/Halo"));
        const QByteArray config =
            QJsonDocument(QJsonObject{{QStringLiteral("directory"), chosen},
                                      {QStringLiteral("approved_roots"),
                                       QJsonArray{chosen, earlier, QStringLiteral("relative")}}})
                .toJson();
        QCOMPARE(oldDownloadFolders(config), (QStringList{chosen, earlier}));
    }

    void downloadsAndDataGoAndOtherFilesStay() {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QDir base(temp.path());
        const QString data = base.filePath(QStringLiteral("Local/moe.ditto.halo.desktop"));
        const QString roaming = base.filePath(QStringLiteral("Roaming/moe.ditto.halo.desktop"));
        const QString chosen = base.filePath(QStringLiteral("Movies"));
        const QString title = QDir(chosen).filePath(QStringLiteral("Loki"));
        const QString defaultFolder = base.filePath(QStringLiteral("Videos/Halo"));

        write(QDir(title).filePath(QStringLiteral("loki.mkv")));
        write(QDir(title).filePath(QStringLiteral("loki-fanart.jpg")));
        write(QDir(title).filePath(QStringLiteral("loki.eng.srt")));
        write(QDir(chosen).filePath(QStringLiteral("film.mkv.part")));
        write(QDir(chosen).filePath(QStringLiteral("film.mkv.part.segments")));
        // Someone else's file in the folder the old app was given.
        write(QDir(chosen).filePath(QStringLiteral("holiday.mp4")));
        QVERIFY(QDir().mkpath(defaultFolder));

        write(QDir(data).filePath(QStringLiteral("downloads-index.json")),
              indexOf({download(title, QStringLiteral("loki.mkv"), QStringLiteral("loki.eng.srt")),
                       download(chosen, QStringLiteral("film.mkv"))}));
        write(QDir(data).filePath(QStringLiteral("downloads-config.json")),
              QJsonDocument(QJsonObject{{QStringLiteral("directory"), chosen}}).toJson());
        write(QDir(data).filePath(QStringLiteral("EBWebView/Default/Cookies")));
        write(QDir(roaming).filePath(QStringLiteral("settings.json")));

        const OldAppLocations locations{{data, roaming}, {defaultFolder}};
        const auto first = removeOldAppData(locations);
        QCOMPARE(first.filesRemoved, 5);
        QCOMPARE(first.filesLeft, 0);

        QVERIFY(!QFileInfo::exists(title));
        QVERIFY(QFileInfo::exists(QDir(chosen).filePath(QStringLiteral("holiday.mp4"))));
        QCOMPARE(QDir(chosen).entryList(QDir::AllEntries | QDir::NoDotAndDotDot),
                 QStringList{QStringLiteral("holiday.mp4")});
        QVERIFY(!QFileInfo::exists(defaultFolder));
        QVERIFY(QFileInfo::exists(base.filePath(QStringLiteral("Videos"))));
        QVERIFY(!QFileInfo::exists(data));
        QVERIFY(!QFileInfo::exists(roaming));

        // Nothing is left to do, and a second run finds nothing.
        const auto second = removeOldAppData(locations);
        QCOMPARE(second.filesRemoved, 0);
        QCOMPARE(second.filesLeft, 0);
    }

    void aFolderUnderAnIndexedNameIsNotTouched() {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QDir base(temp.path());
        const QString data = base.filePath(QStringLiteral("moe.ditto.halo.desktop"));
        const QString root = base.filePath(QStringLiteral("Videos"));
        write(QDir(root).filePath(QStringLiteral("film.mkv/inside.txt")));
        write(QDir(data).filePath(QStringLiteral("downloads-index.json")),
              indexOf({download(root, QStringLiteral("film.mkv"))}));

        const auto result = removeOldAppData(OldAppLocations{{data}, {}});
        QCOMPARE(result.filesRemoved, 0);
        QVERIFY(QFileInfo::exists(QDir(root).filePath(QStringLiteral("film.mkv/inside.txt"))));
    }
};

QTEST_GUILESS_MAIN(OldAppDataTest)
#include "tst_old_app_data.moc"
