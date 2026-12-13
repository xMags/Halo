#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>
#include <QWheelEvent>

#include <algorithm>
#include <memory>

// A shelf moves a card per notch of Shift with the wheel, landing on card
// boundaries, and leaves the plain wheel to the page.
class ShelfTest : public QObject {
    Q_OBJECT

private:
    QQmlEngine engine_;
    std::unique_ptr<QQuickWindow> window_;
    QQuickItem* strip_ = nullptr;

    /// One wheel turn of `delta` (120 a notch) over the shelf's cards.
    void turn(int delta, Qt::KeyboardModifiers modifiers) {
        const QPointF at(200, 200);
        QWheelEvent event(at, window_->mapToGlobal(at), QPoint(), QPoint(0, delta), Qt::NoButton,
                          modifiers, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(window_.get(), &event);
    }

    /// Shows the real cards (they take no focus behind the skeleton) in an
    /// active window.
    void reveal() {
        QObject* const shelf = window_->findChild<QObject*>(QStringLiteral("shelf"));
        QVERIFY(shelf != nullptr);
        shelf->setProperty("revealed", true);
        window_->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window_.get()));
    }

    /// A card of the strip by its name; delegates have no QObject parent,
    /// so they are looked up among the strip's own items.
    [[nodiscard]] QQuickItem* card(const QString& name) const {
        auto* const content = strip_->property("contentItem").value<QQuickItem*>();
        if (content == nullptr) {
            return nullptr;
        }
        const QList<QQuickItem*> cards = content->childItems();
        const auto found = std::ranges::find(cards, name, &QObject::objectName);
        return found == cards.end() ? nullptr : *found;
    }

    [[nodiscard]] qreal settledX() {
        // The glide runs 320 ms.
        QTest::qWait(500);
        return strip_->property("contentX").toReal();
    }

private slots:
    void init() {
        QQmlComponent component(&engine_);
        // Cards 200 wide with 20 between: a step of 220, four in 860.
        component.setData(R"(
import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui
Window {
    width: 900
    height: 420
    visible: true
    Shelf {
        id: shelf
        objectName: "shelf"
        x: 20
        width: 860
        title: "A"
        minimumCardWidth: 200
        cardHeight: 300
        model: 12
        delegate: T.Control {
            objectName: "card" + index
            width: shelf.cardWidth
            height: 300
            focusPolicy: Qt.StrongFocus
        }
    }
}
)",
                          QUrl());
        window_.reset(qobject_cast<QQuickWindow*>(component.create()));
        QVERIFY2(window_, qPrintable(component.errorString()));
        QVERIFY(QTest::qWaitForWindowExposed(window_.get()));
        strip_ = window_->findChild<QQuickItem*>(QStringLiteral("shelfStrip"));
        QVERIFY(strip_ != nullptr);
    }

    void cleanup() { window_.reset(); }

    void shiftWheelMovesOneCardANotch() {
        turn(-120, Qt::ShiftModifier);
        QCOMPARE(settledX(), 220.0);
        turn(-120, Qt::ShiftModifier);
        turn(-120, Qt::ShiftModifier);
        QCOMPARE(settledX(), 660.0);
        turn(120, Qt::ShiftModifier);
        QCOMPARE(settledX(), 440.0);
    }

    void smallTurnsAddUpToACard() {
        // A touchpad's small steps: nothing until a whole notch's worth.
        turn(-40, Qt::ShiftModifier);
        turn(-40, Qt::ShiftModifier);
        QCOMPARE(settledX(), 0.0);
        turn(-40, Qt::ShiftModifier);
        QCOMPARE(settledX(), 220.0);
    }

    void stopsAtTheEnds() {
        turn(120, Qt::ShiftModifier);
        QCOMPARE(settledX(), 0.0);
        // Twelve cards, four in view: eight steps reach the end.
        for (int i = 0; i < 12; ++i) {
            turn(-120, Qt::ShiftModifier);
        }
        QCOMPARE(settledX(), 8 * 220.0);
    }

    void countsTheCardsWhoseArtIsIn() {
        QObject* const shelf = window_->findChild<QObject*>(QStringLiteral("shelf"));
        QVERIFY(shelf != nullptr);
        // Four cards in view: the shelf waits for all four.
        QCOMPARE(shelf->property("needed").toInt(), 4);
        QCOMPARE(shelf->property("settledInView").toInt(), 0);
        for (int i = 0; i < 4; ++i) {
            QVERIFY(QMetaObject::invokeMethod(shelf, "noteSettled", Q_ARG(QVariant, i)));
            QCOMPARE(shelf->property("settledInView").toInt(), i + 1);
        }
    }

    // A card that takes the keyboard focus beyond either edge scrolls in.
    void aFocusedCardIsBroughtIntoView() {
        reveal();
        QQuickItem* const fifth = card(QStringLiteral("card4"));
        QVERIFY(fifth != nullptr);
        fifth->forceActiveFocus(Qt::TabFocusReason);
        // Four in view: the fifth's right edge comes to the strip's.
        QCOMPARE(settledX(), 220.0);
        QQuickItem* const first = card(QStringLiteral("card0"));
        QVERIFY(first != nullptr);
        first->forceActiveFocus(Qt::BacktabFocusReason);
        QCOMPARE(settledX(), 0.0);
    }

    // A click focuses a card too; the strip stays where the pointer left it.
    void aClickedCardDoesNotScrollTheStrip() {
        reveal();
        QQuickItem* const fifth = card(QStringLiteral("card4"));
        QVERIFY(fifth != nullptr);
        fifth->forceActiveFocus(Qt::MouseFocusReason);
        QVERIFY(fifth->hasActiveFocus());
        QCOMPARE(settledX(), 0.0);
    }

    // A context menu or sheet hands focus back to the card it opened from
    // as it closes; that is not the keyboard moving on, so nothing glides.
    void focusBackFromAPopupDoesNotScrollTheStrip() {
        reveal();
        QQuickItem* const fifth = card(QStringLiteral("card4"));
        QVERIFY(fifth != nullptr);
        fifth->forceActiveFocus(Qt::PopupFocusReason);
        QVERIFY(fifth->hasActiveFocus());
        QCOMPARE(settledX(), 0.0);
    }

    void plainWheelLeavesTheStrip() {
        turn(-120, Qt::NoModifier);
        QCOMPARE(settledX(), 0.0);
    }
};

QTEST_MAIN(ShelfTest)
#include "tst_shelf.moc"
