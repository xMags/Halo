#include "downloads/Containment.h"
#include "rules/PlayableSource.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using halo::core::classifyPlayableSource;
using halo::core::PlayableSource;
using Qt::Literals::StringLiterals::operator""_s;

class PlayableSourceTest : public QObject {
    Q_OBJECT

private slots:
    void webAddressesPlay() {
        QCOMPARE(classifyPlayableSource(u"https://cdn.test/a.mkv?token=1"_s, {}),
                 PlayableSource::Web);
        QCOMPARE(classifyPlayableSource(u"HTTP://cdn.test/a.mkv"_s, {}), PlayableSource::Web);
    }

    void mpvProtocolsSharesAndOtherSchemesAreRefused() {
        for (const QString& source :
             {u"edl://%10%https://a.test/x;C:/Windows/win.ini"_s, u"av://lavfi:anullsrc"_s,
              u"memory://text"_s, u"file:///C:/Windows/win.ini"_s, u"\\\\host\\share\\a.mkv"_s,
              u"//host/share/a.mkv"_s, u"https://"_s, u"ytdl://x"_s, u"relative/a.mkv"_s,
              QString()}) {
            QVERIFY2(classifyPlayableSource(source, {}) == PlayableSource::Refused,
                     qPrintable(source));
        }
    }

    void onlyAFileInsideADownloadFolderPlaysFromDisk() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QVERIFY(QDir(dir.path()).mkpath(u"downloads/Film"_s));
        const QString saved = dir.filePath(u"downloads/Film/film.mkv"_s);
        const QString outside = dir.filePath(u"elsewhere.mkv"_s);
        for (const QString& path : {saved, outside}) {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
        }
        const QStringList roots =
            halo::core::downloads::resolveRoots({dir.filePath(u"downloads"_s)});
        QCOMPARE(classifyPlayableSource(saved, roots), PlayableSource::Saved);
        QCOMPARE(classifyPlayableSource(QDir::toNativeSeparators(saved), roots),
                 PlayableSource::Saved);
        QCOMPARE(classifyPlayableSource(outside, roots), PlayableSource::Refused);
        QCOMPARE(classifyPlayableSource(dir.filePath(u"downloads/Film/gone.mkv"_s), roots),
                 PlayableSource::Refused);
    }
};

QTEST_GUILESS_MAIN(PlayableSourceTest)
#include "tst_playable_source.moc"
