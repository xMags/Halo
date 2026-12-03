#include "browse/SourcePresentation.h"

#include <QTest>

using namespace halo::core;
using Qt::Literals::StringLiterals::operator""_s;

class SourcePresentationTest : public QObject {
    Q_OBJECT

private slots:
    void tiersAreCoarserThanResolutions() {
        QCOMPARE(tierOf(Quality::P2160), QualityTier::UltraHd);
        QCOMPARE(tierOf(Quality::P1440), QualityTier::FullHd);
        QCOMPARE(tierOf(Quality::P1080), QualityTier::FullHd);
        QCOMPARE(tierOf(Quality::P720), QualityTier::Hd);
        QCOMPARE(tierOf(Quality::Sd), QualityTier::Lower);
        QCOMPARE(tierOf(std::nullopt), QualityTier::Lower);
        QCOMPARE(tierLabel(QualityTier::FullHd), u"Full HD"_s);
    }

    void medalsStampPlateTagAndMetal() {
        QCOMPARE(medalFor(Quality::P2160, u"HDR10"_s),
                 (Medal{u"4K"_s, u"HDR"_s, MedalFinish::Gold}));
        QCOMPARE(medalFor(Quality::P2160, u"DV"_s), (Medal{u"4K"_s, u"DV"_s, MedalFinish::Gold}));
        QCOMPARE(medalFor(Quality::P2160, std::nullopt),
                 (Medal{u"4K"_s, u"UHD"_s, MedalFinish::Gold}));
        QCOMPARE(medalFor(Quality::P1080, u"SDR"_s),
                 (Medal{u"1080p"_s, u"FHD"_s, MedalFinish::Silver}));
        QCOMPARE(medalFor(Quality::P1440, u"SDR"_s),
                 (Medal{u"1440p"_s, u"QHD"_s, MedalFinish::Silver}));
        QCOMPARE(medalFor(Quality::P720, std::nullopt),
                 (Medal{u"720p"_s, u"HD"_s, MedalFinish::Bronze}));
        QCOMPARE(medalFor(Quality::P480, std::nullopt),
                 (Medal{u"480p"_s, std::nullopt, MedalFinish::Plain}));
        QCOMPARE(medalFor(std::nullopt, std::nullopt),
                 (Medal{u"—"_s, std::nullopt, MedalFinish::Plain}));
    }

    void statusFollowsWhatTheAddonSaid() {
        StreamInfo info;
        QCOMPARE(statusOf(info), SourceStatus::Unknown);
        info.cached = true;
        QCOMPARE(statusOf(info), SourceStatus::Instant);
        info.cached = false;
        QCOMPARE(statusOf(info), SourceStatus::Uncached);
        QCOMPARE(speedOf(SourceStatus::Instant), StartSpeed::Immediate);
        QCOMPARE(speedOf(SourceStatus::Unknown), StartSpeed::NeedsDownload);
        QCOMPARE(statusLabel(SourceStatus::Instant), u"Plays instantly"_s);
        QCOMPARE(statusLabel(SourceStatus::Unknown), u"May download before it plays"_s);
    }

    void sizesAreBinaryGigabytes() {
        QCOMPARE(formatStreamSize(9'040'000'000), u"8.42 GB"_s);
        QCOMPARE(formatStreamSize(34'200'000'000), u"31.9 GB"_s);
        QCOMPARE(formatStreamSize(std::nullopt), u"UNKNOWN"_s);
    }

    void theMetaLineNamesOnlyWhatTheReleaseSaid() {
        StreamInfo info;
        info.codec = u"HEVC"_s;
        info.audio = u"DDP 5.1"_s;
        info.sizeBytes = 9'040'000'000;
        QCOMPARE(metaLine(info), u"HEVC · DDP 5.1 · 8.42 GB"_s);
        QCOMPARE(metaLine({}), QString());
        QCOMPARE(bitrateWarning(SourceFit::OverBudget), u"May buffer on this connection"_s);
        QVERIFY(bitrateWarning(SourceFit::ExceedsScreen).isEmpty());
    }

    void anAddonNameThatLooksLikeALinkOrAKeyIsHidden() {
        QCOMPARE(sanitizeAddonName(u"AcmeStreams"_s), u"AcmeStreams"_s);
        QCOMPARE(sanitizeAddonName(std::nullopt), u"An addon"_s);
        QCOMPARE(sanitizeAddonName(u"https://x.test/manifest.json"_s), u"An addon"_s);
        QCOMPARE(sanitizeAddonName(u"a/b"_s), u"An addon"_s);
        QCOMPARE(sanitizeAddonName(u"abcdefghijklmnopqrstuvwxyz0123456789"_s), u"An addon"_s);
        QCOMPARE(sanitizeAddonName(u"  \u0001  "_s), u"An addon"_s);
    }
};

QTEST_APPLESS_MAIN(SourcePresentationTest)
#include "tst_source_presentation.moc"
