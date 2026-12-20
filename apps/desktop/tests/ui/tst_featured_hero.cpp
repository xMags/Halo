#include "FakeBrowser.h"
#include "FakeTransport.h"
#include "art/HeroLogoJudge.h"
#include "auth/SessionManager.h"
#include "models/AppData.h"
#include "models/LibraryModel.h"
#include "secrets/SecretStore.h"

#include <QElapsedTimer>
#include <QJsonObject>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>
#include <QVariantList>

#include <memory>

using Qt::Literals::StringLiterals::operator""_s;

// The Home carousel takes Left and Right while it has the keyboard focus:
// a slide back or on, wrapping at either end, and the carousel no longer
// moves on by itself.
class FeaturedHeroTest : public QObject {
    Q_OBJECT

private:
    QTemporaryDir dir_;
    QQmlEngine engine_;
    std::shared_ptr<halo::testing::FakeTransport> transport_ =
        std::make_shared<halo::testing::FakeTransport>();
    halo::testing::FakeBrowser browser_;
    std::unique_ptr<halo::core::SessionManager> sessions_;
    std::unique_ptr<QSettings> settings_;
    std::unique_ptr<halo::app::AppData> data_;
    std::unique_ptr<halo::app::LibraryModel> library_;
    halo::app::HeroLogoJudge judge_;
    std::unique_ptr<QQuickWindow> window_;
    QQuickItem* hero_ = nullptr;

    void press(Qt::Key key) { QTest::keyClick(window_.get(), key); }
    [[nodiscard]] int index() const { return hero_->property("index").toInt(); }

private slots:
    void initTestCase() {
        QVERIFY(dir_.isValid());
        sessions_ = std::make_unique<halo::core::SessionManager>(halo::core::SessionManager::Options{
            u"https://halo.test"_s, transport_, std::make_shared<halo::core::MemorySecretStore>(),
            &browser_, [] { return qint64{1'800'000'000'000}; }});
        settings_ = std::make_unique<QSettings>(dir_.filePath(u"s.ini"_s), QSettings::IniFormat);
        data_ = std::make_unique<halo::app::AppData>(*sessions_, *settings_);
        library_ = std::make_unique<halo::app::LibraryModel>(*data_);
    }

    void init() {
        QQmlComponent component(&engine_);
        component.setData(R"(
import QtQuick
import Halo.App
import Halo.Ui
Window {
    id: win
    required property LibraryModel library
    required property HeroLogoJudge judge
    width: 1200
    height: 600
    visible: true
    FeaturedHero {
        objectName: "hero"
        // Clear of the window's corner, where the offscreen platform keeps
        // the pointer: hovered, the carousel would hold still.
        y: 150
        width: 1200
        titles: [{ type: "movie", id: "tt1", name: "One" }, { type: "movie", id: "tt2", name: "Two" },
                 { type: "movie", id: "tt3", name: "Three" }]
        gutter: 24
        heroHeight: 420
        titleSize: 40
        library: win.library
        heroLogo: win.judge
    }
}
)",
                          QUrl());
        window_.reset(qobject_cast<QQuickWindow*>(component.createWithInitialProperties(
            {{u"library"_s, QVariant::fromValue(library_.get())},
             {u"judge"_s, QVariant::fromValue(&judge_)}})));
        QVERIFY2(window_, qPrintable(component.errorString()));
        QVERIFY(QTest::qWaitForWindowExposed(window_.get()));
        hero_ = window_->findChild<QQuickItem*>(u"hero"_s);
        QVERIFY(hero_ != nullptr);
        hero_->forceActiveFocus(Qt::TabFocusReason);
        QTRY_VERIFY(hero_->hasActiveFocus());
    }

    void cleanup() { window_.reset(); }

    void arrowsMoveBetweenSlides() {
        QCOMPARE(index(), 0);
        press(Qt::Key_Right);
        QCOMPARE(index(), 1);
        press(Qt::Key_Right);
        QCOMPARE(index(), 2);
        press(Qt::Key_Left);
        QCOMPARE(index(), 1);
        QCOMPARE(hero_->property("autoAdvance").toBool(), false);
    }

    void arrowsWrapAtTheEnds() {
        press(Qt::Key_Left);
        QCOMPARE(index(), 2);
        press(Qt::Key_Right);
        QCOMPARE(index(), 0);
    }

    // Left alone, the carousel moves on once the active pip has filled: not
    // before its dwell, and not long after.
    void movesOnByItselfAfterItsDwell() {
        QTRY_VERIFY(hero_->property("slideShown").toBool());
        QElapsedTimer clock;
        clock.start();
        const int dwell = hero_->property("dwell").toInt();
        QTRY_COMPARE_WITH_TIMEOUT(index(), 1, dwell + 3000);
        QVERIFY2(clock.elapsed() >= dwell - 200, qPrintable(QString::number(clock.elapsed())));
    }

    // A backdrop that cannot be loaded (this engine has no picture provider
    // at all) leaves its slide without a picture instead of holding it back.
    void aBackdropThatFailsDoesNotHoldTheCarousel() {
        hero_->setProperty(
            "titles",
            QVariantList{QVariantMap{{u"type"_s, u"movie"_s},
                                     {u"id"_s, u"tt7"_s},
                                     {u"name"_s, u"Seven"_s},
                                     {u"background"_s, u"https://art.test/seven.jpg"_s}},
                         QVariantMap{{u"type"_s, u"movie"_s},
                                     {u"id"_s, u"tt8"_s},
                                     {u"name"_s, u"Eight"_s},
                                     {u"background"_s, u"https://art.test/eight.jpg"_s}}});
        QTRY_VERIFY(hero_->property("slideReady").toBool());
        QTRY_VERIFY(hero_->property("slideShown").toBool());
        // The next slide's backdrop fails behind the first: it still comes in.
        press(Qt::Key_Right);
        QCOMPARE(index(), 1);
        QTRY_VERIFY(hero_->property("slideReady").toBool());
        QTRY_VERIFY(hero_->property("slideShown").toBool());
    }

    void showsWhenTheTitleIsSaved() {
        // Signed in, with a server that keeps whatever library it is sent.
        transport_->queue.push_back(halo::testing::FakeTransport::json(
            200, QJsonObject{{u"token"_s, u"t1"_s}, {u"expiresAt"_s, 1'900'000'000'000.0}}));
        bool signedIn = false;
        sessions_->local().signIn(u"https://halo.test"_s, u"admin"_s, u"pw"_s,
                                  [&signedIn](halo::core::Result<std::monostate> answer) {
                                      signedIn = answer.has_value();
                                  });
        QTRY_VERIFY(signedIn);
        sessions_->activate(halo::core::SessionManager::Kind::Local);
        transport_->fallback = [](const halo::core::HttpRequest& request) {
            if (request.method == "PUT" && request.url.path() == u"/library"_s) {
                return halo::testing::FakeTransport::text(200, request.body);
            }
            return halo::testing::FakeTransport::text(404, "");
        };

        QCOMPARE(hero_->property("inLibrary").toBool(), false);
        const QVariantMap title{{u"type"_s, u"movie"_s}, {u"id"_s, u"tt1"_s}, {u"name"_s, u"One"_s}};
        library_->toggle(title);
        QTRY_VERIFY(library_->contains(title));
        QTRY_COMPARE(hero_->property("inLibrary").toBool(), true);
    }
};

QTEST_MAIN(FeaturedHeroTest)
#include "tst_featured_hero.moc"
