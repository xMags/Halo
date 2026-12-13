#include "downloads/DownloadTypes.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

using namespace halo::core::downloads;
using Qt::Literals::StringLiterals::operator""_s;

/// Reads a copy of the Tauri app's download index with this app's record
/// reader, to show an existing install's downloads would be understood. Set
/// HALO_TAURI_DATA to that app's data folder to run it; it is only ever read
/// (a copy goes to a temporary folder first) and no engine is started on it,
/// since a queued record would begin transferring.
class DownloadImportTest : public QObject {
    Q_OBJECT

private slots:
    void everyRecordOfTheTauriIndexIsUnderstood() {
        const QString source = qEnvironmentVariable("HALO_TAURI_DATA");
        if (source.isEmpty()) {
            QSKIP("HALO_TAURI_DATA is not set");
        }
        QTemporaryDir copy;
        QVERIFY(copy.isValid());
        QVERIFY(QFile::copy(QDir(source).filePath(u"downloads-index.json"_s),
                            copy.filePath(u"downloads-index.json"_s)));
        QFile file(copy.filePath(u"downloads-index.json"_s));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QJsonObject index = QJsonDocument::fromJson(file.readAll()).object();
        QCOMPARE(index.value(u"version"_s).toInt(), 1);
        const QJsonArray entries = index.value(u"entries"_s).toArray();
        int understood = 0;
        for (const QJsonValue& value : entries) {
            const auto record = Record::fromJson(value.toObject());
            QVERIFY2(record.has_value(), "a record of the Tauri index was not understood");
            QVERIFY(!record->jobId.isEmpty());
            QVERIFY(QDir::isAbsolutePath(record->rootPath));
            ++understood;
        }
        qInfo().noquote() << "records understood:" << understood << "of" << entries.size();
        QCOMPARE(understood, static_cast<int>(entries.size()));
    }
};

QTEST_MAIN(DownloadImportTest)
#include "tst_download_import.moc"
