#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>

#include <memory>

// A long grid builds its cards only near the view, follows a scroll, and
// builds none while its page is hidden.
class NearSlotTest : public QObject {
    Q_OBJECT

private:
    QQmlEngine engine_;
    std::unique_ptr<QQuickWindow> window_;
    QQuickItem* view_ = nullptr;
    QQuickItem* page_ = nullptr;

    QQuickItem* column_ = nullptr;

    /// Slot `index` holds its card. A Repeater's items have no QObject
    /// parent, so they are looked up among the column's own items.
    [[nodiscard]] bool built(int index) const {
        const QString name = QStringLiteral("slot%1").arg(index);
        for (const QQuickItem* slot : column_->childItems()) {
            if (slot->objectName() == name) {
                return slot->property("item").value<QQuickItem*>() != nullptr;
            }
        }
        return false;
    }

private slots:
    void init() {
        QQmlComponent component(&engine_);
        // 200 cells of 100 px in a column, in a 400 px view: the near stretch
        // reaches a screen and a step (240) past either side.
        component.setData(R"(
import QtQuick
import Halo.App
import Halo.Ui
Window {
    width: 300
    height: 400
    visible: true
    Item {
        id: page
        objectName: "page"
        anchors.fill: parent
        readonly property rect nearWindow: {
            const step = 240
            const from = Math.floor(view.contentY / step) * step
            return Qt.rect(view.contentHeight, from - view.height - step, 0, view.height * 3 + step * 2)
        }
        Flickable {
            id: view
            objectName: "view"
            anchors.fill: parent
            contentHeight: column.height
            Column {
                id: column
                objectName: "column"
                Repeater {
                    model: 200
                    NearSlot {
                        required property int index
                        objectName: "slot" + index
                        width: 300
                        height: 100
                        flickable: view
                        nearWindow: page.nearWindow
                        live: page.visible
                        sourceComponent: Rectangle { color: "teal" }
                    }
                }
            }
        }
    }
}
)",
                          QUrl());
        window_.reset(qobject_cast<QQuickWindow*>(component.create()));
        QVERIFY2(window_, qPrintable(component.errorString()));
        // The window builds asynchronous items in the time its frames leave,
        // as the app's window does.
        if (engine_.incubationController() == nullptr) {
            engine_.setIncubationController(window_->incubationController());
        }
        QVERIFY(QTest::qWaitForWindowExposed(window_.get()));
        view_ = window_->findChild<QQuickItem*>(QStringLiteral("view"));
        page_ = window_->findChild<QQuickItem*>(QStringLiteral("page"));
        column_ = window_->findChild<QQuickItem*>(QStringLiteral("column"));
        QVERIFY(view_ != nullptr && page_ != nullptr && column_ != nullptr);
    }

    void cleanup() { window_.reset(); }

    void buildsOnlyTheCardsNearTheView() {
        // In view and the screen and step below (to y 1040): slots 0 to 10.
        QTRY_VERIFY(built(0));
        QTRY_VERIFY(built(10));
        QVERIFY(!built(11));
        QVERIFY(!built(100));
    }

    void followsAScroll() {
        QTRY_VERIFY(built(0));
        view_->setProperty("contentY", 10000);
        QTRY_VERIFY(built(100));
        QTRY_VERIFY(!built(0));
    }

    void buildsNothingWhileThePageIsHidden() {
        QTRY_VERIFY(built(0));
        page_->setVisible(false);
        QTRY_VERIFY(!built(0));
        page_->setVisible(true);
        QTRY_VERIFY(built(0));
    }
};

QTEST_MAIN(NearSlotTest)
#include "tst_near_slot.moc"
