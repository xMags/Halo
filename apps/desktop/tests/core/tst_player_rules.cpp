#include "rules/Chapters.h"
#include "rules/PlayerRules.h"

#include <QTest>

#include <limits>

using namespace Qt::Literals::StringLiterals;

namespace {

using halo::core::DecodedPicture;
using halo::core::SubtitleFormat;

/// The cases of the retired Tauri client's `tests/playerLogic.test.ts`, one for one.
class PlayerRulesTest : public QObject {
    Q_OBJECT

private slots:
    void qualityIsClassedByPixelsAndRangeReplacesTheTag() {
        const auto medal = [](int width, int height, const QString& gamma = {}, bool dv = false) {
            return halo::core::classifyVideoQuality(DecodedPicture{width, height, gamma, dv});
        };
        const auto expect = [](const auto& got, const QString& plate, const QString& tag,
                               const QString& finish) {
            QVERIFY(got.has_value());
            QCOMPARE(got->plate, plate);
            QCOMPARE(got->tag, tag);
            QCOMPARE(got->finish, finish);
        };
        expect(medal(3840, 1600), u"4K"_s, u"UHD"_s, u"gold"_s);
        expect(medal(1920, 800), u"1080p"_s, u"FHD"_s, u"silver"_s);
        expect(medal(1280, 720, u"pq"_s), u"720p"_s, u"HDR"_s, u"bronze"_s);
        expect(medal(3840, 2160, u"pq"_s, true), u"4K"_s, u"DV"_s, u"gold"_s);
        expect(medal(720, 480, u"hlg"_s), u"SD"_s, u"HLG"_s, u"plain"_s);
        expect(medal(720, 480), u"SD"_s, QString(), u"plain"_s);
        QVERIFY(!medal(0, 0).has_value());
    }

    void subtitleControlsGreyOutWhatCannotChangeTheTrack() {
        QCOMPARE(halo::core::subtitleFormat(u"hdmv_pgs_subtitle"_s), SubtitleFormat::Bitmap);
        QCOMPARE(halo::core::subtitleFormat(u"subrip"_s), SubtitleFormat::Text);
        QCOMPARE(halo::core::subtitleFormat(u"ASS"_s), SubtitleFormat::Styled);
        QCOMPARE(halo::core::subtitleFormat(QString()), SubtitleFormat::Unknown);

        const auto controls = [](SubtitleFormat format, bool keep) {
            const auto got = halo::core::subtitleControls(format, keep);
            return std::pair{got.trackStyling, got.looks};
        };
        QCOMPARE(controls(SubtitleFormat::Bitmap, true), (std::pair{false, false}));
        QCOMPARE(controls(SubtitleFormat::Text, true), (std::pair{false, true}));
        QCOMPARE(controls(SubtitleFormat::Styled, true), (std::pair{true, false}));
        QCOMPARE(controls(SubtitleFormat::Styled, false), (std::pair{true, true}));
        QCOMPARE(controls(SubtitleFormat::Unknown, true), (std::pair{true, true}));
    }

    void chaptersAreCleanedBeforeTheyMarkTheBar() {
        using halo::core::Chapter;
        using halo::core::chapterAt;
        using halo::core::usableChapters;
        const double nan = std::numeric_limits<double>::quiet_NaN();
        const QList<Chapter> chapters = usableChapters(
            {{600.0, u" Act two "_s}, {0.0, u"Opening"_s}, {600.4, u"Too close"_s}, {nan, u"Broken"_s},
             {-5.0, u"Before"_s}, {2400.0, QString()}, {3700.0, u"Past the end"_s}},
            3600.0);
        QCOMPARE(chapters, (QList<Chapter>{{0.0, u"Opening"_s}, {600.0, u"Act two"_s},
                                           {2400.0, u"Chapter 3"_s}}));
        // mpv's stand-in for a missing name is no name.
        QCOMPARE(usableChapters({{0.0, u"(unnamed)"_s}, {60.0, u"(unnamed)"_s}}, 3600.0),
                 (QList<Chapter>{{0.0, u"Chapter 1"_s}, {60.0, u"Chapter 2"_s}}));
        // One chapter marks nothing.
        QVERIFY(usableChapters({{0.0, u"All"_s}}, 3600.0).isEmpty());
        // The length not known yet: none are dropped for it.
        QCOMPARE(usableChapters({{0.0, u"A"_s}, {5000.0, u"B"_s}}, 0.0).size(), 2);

        QCOMPARE(chapterAt(chapters, 0.0), 0);
        QCOMPARE(chapterAt(chapters, 599.9), 0);
        QCOMPARE(chapterAt(chapters, 600.0), 1);
        QCOMPARE(chapterAt(chapters, 9999.0), 2);
        QCOMPARE(chapterAt({}, 10.0), -1);
        QCOMPARE(chapterAt(QList<Chapter>{{30.0, u"Late"_s}, {60.0, u"Later"_s}}, 10.0), -1);
    }

    void aSavedPositionWaitsForTheLengthButNotForever() {
        using halo::core::ResumeStep;
        using halo::core::resumeStep;
        // The length is known: resumed inside it, not at or past its end.
        QCOMPARE(resumeStep(2100.0, 3600.0, 0.0, false), ResumeStep::Seek);
        QCOMPARE(resumeStep(2100.0, 60.0, 0.0, false), ResumeStep::Skip);
        QCOMPARE(resumeStep(57.0, 60.0, 0.0, false), ResumeStep::Skip);
        // Not known yet: waited for, then resumed anyway.
        QCOMPARE(resumeStep(2100.0, 0.0, 0.0, false), ResumeStep::Wait);
        QCOMPARE(resumeStep(2100.0, 0.0, 1.0, true), ResumeStep::Seek);
        // Learned late, after the viewer played or sought on: their place wins.
        QCOMPARE(resumeStep(2100.0, 3600.0, 40.0, false), ResumeStep::Skip);
        QCOMPARE(resumeStep(2100.0, 0.0, 40.0, true), ResumeStep::Skip);
        // Near the start is not worth it.
        QCOMPARE(resumeStep(3.0, 3600.0, 0.0, false), ResumeStep::Skip);
    }
};

}  // namespace

QTEST_GUILESS_MAIN(PlayerRulesTest)
#include "tst_player_rules.moc"
