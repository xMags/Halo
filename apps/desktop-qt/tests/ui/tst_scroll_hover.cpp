#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>

#include <memory>

// A card's hover is held back while a view around it scrolls, and arrives
// once the scroll settles if the pointer is still on the card.
class ScrollHoverTest : public QObject {
    Q_OBJECT

private:
    QQmlEngine engine_;
    std::unique_ptr<QQuickWindow> window_;
    QQuickItem* card_ = nullptr;
    QQuickItem* view_ = nullptr;
    QQuickItem* row_ = nullptr;

    [[nodiscard]] bool lit() const { return card_->property("lit").toBool(); }
    void point(bool inside) { card_->setProperty("pointerOn", inside); }

private slots:
    void init() {
        QQmlComponent component(&engine_);
        component.setData(R"(
import QtQuick
import Halo.App
Window {
    width: 400
    height: 300
    visible: true
    Flickable {
        objectName: "view"
        anchors.fill: parent
        contentHeight: 2000
        // A row that scrolls sideways inside the page.
        Flickable {
            objectName: "row"
            width: 400
            height: 200
            contentWidth: 2000
            Item {
                objectName: "card"
                property bool pointerOn: false
                readonly property bool lit: ScrollHover.lit
                ScrollHover.inside: pointerOn
                width: 100
                height: 150
            }
        }
    }
}
)",
                          QUrl());
        window_.reset(qobject_cast<QQuickWindow*>(component.create()));
        QVERIFY2(window_, qPrintable(component.errorString()));
        QVERIFY(QTest::qWaitForWindowExposed(window_.get()));
        card_ = window_->findChild<QQuickItem*>(QStringLiteral("card"));
        view_ = window_->findChild<QQuickItem*>(QStringLiteral("view"));
        row_ = window_->findChild<QQuickItem*>(QStringLiteral("row"));
        QVERIFY(card_ != nullptr && view_ != nullptr && row_ != nullptr);
    }

    void cleanup() { window_.reset(); }

    void hoversAtOnceOnAStillPage() {
        point(true);
        QVERIFY(lit());
        point(false);
        QVERIFY(!lit());
    }

    void waitsForThePageToSettle() {
        view_->setProperty("contentY", 40);
        point(true);
        QVERIFY(!lit());
        QTRY_VERIFY_WITH_TIMEOUT(lit(), 1000);
    }

    void waitsForASidewaysRowToo() {
        row_->setProperty("contentX", 40);
        point(true);
        QVERIFY(!lit());
        QTRY_VERIFY_WITH_TIMEOUT(lit(), 1000);
    }

    void neverLightsOnceThePointerHasLeft() {
        view_->setProperty("contentY", 40);
        point(true);
        point(false);
        QTest::qWait(400);
        QVERIFY(!lit());
    }
};

QTEST_MAIN(ScrollHoverTest)
#include "tst_scroll_hover.moc"
