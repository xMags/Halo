#include "browse/HeroLogoPolicy.h"

#include <QByteArray>
#include <QTest>

#include <array>
#include <cmath>
#include <optional>

using namespace halo::core;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

/// `count` pixels of one straight-alpha RGBA colour.
QByteArray pixels(int count, std::array<unsigned char, 4> rgba) {
    QByteArray bytes;
    for (int i = 0; i < count; ++i) {
        for (const unsigned char channel : rgba) {
            bytes.append(static_cast<char>(channel));
        }
    }
    return bytes;
}

bool near(std::optional<double> actual, double expected) {
    return actual.has_value() && std::abs(*actual - expected) < 0.001;
}

}  // namespace

// The cases of the retired Tauri client's tests/heroLogoPolicy.test.ts.
class HeroLogoPolicyTest : public QObject {
    Q_OBJECT

private slots:
    void onlyAnAbsoluteHttpsAddressIsFetched() {
        QVERIFY(isHeroLogoUrl(u"https://images.metahub.space/logo/medium/tt1/img"_s));
        QVERIFY(isHeroLogoUrl(u"HTTPS://example.com/logo.png"_s));
        QVERIFY(!isHeroLogoUrl(u"http://example.com/logo.png"_s));
        QVERIFY(!isHeroLogoUrl(u"https://"_s));
        QVERIFY(!isHeroLogoUrl(u"https://example.com/a logo.png"_s));
        QVERIFY(!isHeroLogoUrl(u"data:image/png;base64,AAAA"_s));
    }

    void luminanceWeighsVisiblePixelsByOpacity() {
        QVERIFY(near(heroLogoLuminance(pixels(4, {255, 255, 255, 255})), 1));
        QVERIFY(near(heroLogoLuminance(pixels(4, {0, 0, 0, 255})), 0));
        // Clear pixels count for nothing, whatever colour they hold.
        QVERIFY(near(heroLogoLuminance(pixels(1, {255, 255, 255, 255}) + pixels(3, {0, 0, 0, 0})), 1));
        // Half white at full opacity, half black at a third: mostly white.
        QVERIFY(near(heroLogoLuminance(pixels(1, {255, 255, 255, 255}) + pixels(1, {0, 0, 0, 85})),
                     0.75));
    }

    void aFaintLogoOrPartialPixelsCannotBeJudged() {
        QCOMPARE(heroLogoLuminance(pixels(1000, {255, 255, 255, 0})), std::nullopt);
        QCOMPARE(heroLogoLuminance(QByteArray("\xff\xff\xff", 3)), std::nullopt);
        QCOMPARE(heroLogoLuminance({}), std::nullopt);
        QCOMPARE(heroLogoCoverage(QByteArray("\x01\x02\x03", 3)), std::nullopt);
    }

    void coverageIsTheMeanOpacity() {
        QCOMPARE(heroLogoCoverage(pixels(4, {255, 255, 255, 255})), std::optional<double>(1.0));
        QCOMPARE(heroLogoCoverage(pixels(1, {255, 255, 255, 255}) + pixels(3, {0, 0, 0, 0})),
                 std::optional<double>(0.25));
    }

    void theDarkThemeShowsALogoAsDrawn() {
        QCOMPARE(chooseHeroLogoTreatment(1.0, 0.3, false), HeroLogoTreatment::Original);
        QCOMPARE(chooseHeroLogoTreatment(std::nullopt, std::nullopt, false),
                 HeroLogoTreatment::Original);
        // A dark red, and black letters in a red outline.
        QCOMPARE(chooseHeroLogoTreatment(0.084, 0.3, false), HeroLogoTreatment::Original);
        QCOMPARE(chooseHeroLogoTreatment(0.05, 0.3, false), HeroLogoTreatment::Original);
    }

    void theDarkThemeInksABlackLogoButNotABlackPicture() {
        QCOMPARE(chooseHeroLogoTreatment(0.011, 0.17, false), HeroLogoTreatment::Inked);
        QCOMPARE(chooseHeroLogoTreatment(0.0, 0.9, false), HeroLogoTreatment::Inked);
        QCOMPARE(chooseHeroLogoTreatment(0.011, 0.95, false), HeroLogoTreatment::Original);
        QCOMPARE(chooseHeroLogoTreatment(0.011, std::nullopt, false), HeroLogoTreatment::Original);
    }

    void theLightThemeKeepsDarkInksLightAndNamesTheRest() {
        QCOMPARE(chooseHeroLogoTreatment(0.2, 0.3, true), HeroLogoTreatment::Original);
        QCOMPARE(chooseHeroLogoTreatment(0.55, 0.3, true), HeroLogoTreatment::Original);
        QCOMPARE(chooseHeroLogoTreatment(0.9, 0.3, true), HeroLogoTreatment::Inked);
        QCOMPARE(chooseHeroLogoTreatment(0.9, 0.9, true), HeroLogoTreatment::Inked);
        QCOMPARE(chooseHeroLogoTreatment(0.9, 0.95, true), HeroLogoTreatment::Name);
        QCOMPARE(chooseHeroLogoTreatment(0.9, std::nullopt, true), HeroLogoTreatment::Name);
        QCOMPARE(chooseHeroLogoTreatment(std::nullopt, 0.3, true), HeroLogoTreatment::Name);
    }
};

QTEST_APPLESS_MAIN(HeroLogoPolicyTest)
#include "tst_hero_logo_policy.moc"
