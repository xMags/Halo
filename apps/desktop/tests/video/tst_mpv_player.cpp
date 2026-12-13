#include "mpv/MpvPlayer.h"

#include <QSignalSpy>
#include <QStandardPaths>
#include <QString>
#include <QTest>

class MpvPlayerTest final : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }

    void decoderChoiceAppliesAtTheNextOpen() {
        bool enabled = false;
        halo::mpv::MpvPlayer player([&enabled] { return enabled; });
        QVERIFY2(player.available(), qPrintable(player.errorText()));
        QCOMPARE(player.propertyString("dscale"), QStringLiteral("lanczos"));
        // Audio only keeps this test independent of a display and GPU. Read
        // the decoder policy, not whether this PC can accelerate a codec.
        QVERIFY(player.setPropertyString("ao", "null"));
        QSignalSpy loaded(&player, &halo::mpv::MpvPlayer::fileLoaded);
        QSignalSpy finished(&player, &halo::mpv::MpvPlayer::shutdownFinished);
        const QString source = QStringLiteral("av://lavfi:anullsrc");
        player.loadFile(source);
        QTRY_COMPARE(loaded.count(), 1);
        QCOMPARE(player.propertyString("hwdec"), QStringLiteral("no"));

        enabled = true;
        QCOMPARE(player.propertyString("hwdec"), QStringLiteral("no"));
        player.loadFile(source);
        QTRY_COMPARE(loaded.count(), 2);
        QCOMPARE(player.propertyString("hwdec"), QStringLiteral("auto-safe"));

        enabled = false;
        QCOMPARE(player.propertyString("hwdec"), QStringLiteral("auto-safe"));
        player.loadFile(source);
        QTRY_COMPARE(loaded.count(), 3);
        QCOMPARE(player.propertyString("hwdec"), QStringLiteral("no"));

        player.shutdown();
        player.shutdown();
        player.loadFile(source);
        QTRY_COMPARE(finished.count(), 1);
        QCOMPARE(loaded.count(), 3);
    }
};

QTEST_GUILESS_MAIN(MpvPlayerTest)
#include "tst_mpv_player.moc"
