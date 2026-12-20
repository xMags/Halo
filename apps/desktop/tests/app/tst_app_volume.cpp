#include "models/AppVolume.h"
#include "mpv/MpvPlayer.h"

#include <QSignalSpy>
#include <QTest>

#include <clocale>
#include <memory>

using halo::app::AppVolume;

/// Before any audio has played there is no session in the system's mixer.
/// Where one is sure to come, the slider is on its scale from the start.
class AppVolumeTest : public QObject {
    Q_OBJECT

private:
    std::unique_ptr<halo::mpv::MpvPlayer> player_;

private slots:
    void initTestCase() {
        // libmpv refuses to start unless numbers are read the C way.
        std::setlocale(LC_NUMERIC, "C");
    }

    void init() {
        player_ = std::make_unique<halo::mpv::MpvPlayer>([] { return false; });
        QVERIFY2(player_->available(), qPrintable(player_->errorText()));
        // No sound device: no session ever appears.
        QVERIFY(player_->setPropertyString("ao", "null"));
    }

    void cleanup() { player_.reset(); }

    void fullVolumeFillsTheSliderBeforeAudioPlays() {
        const AppVolume volume(*player_);
        QVERIFY(!volume.usesMixer());
        QCOMPARE(volume.volume(), 100);
        QCOMPARE(volume.maximum(),
                 AppVolume::kExpectsMixer ? AppVolume::kMixerMaximum : AppVolume::kPlayerMaximum);
    }

    void aLevelSetBeforeTheSessionPlaysThroughMpv() {
        AppVolume volume(*player_);
        QSignalSpy changed(&volume, &AppVolume::changed);
        volume.setVolume(40);
        QCOMPARE(volume.volume(), 40);
        QVERIFY(!changed.isEmpty());
        QTRY_COMPARE(player_->volume(), 40.0);
    }

    void theSliderStopsAtItsMaximum() {
        AppVolume volume(*player_);
        volume.setVolume(1000);
        QCOMPARE(volume.volume(), volume.maximum());
    }
};

QTEST_GUILESS_MAIN(AppVolumeTest)
#include "tst_app_volume.moc"
