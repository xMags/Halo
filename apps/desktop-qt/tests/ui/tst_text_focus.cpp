#include "window/TextFocusRelease.h"

#include <QMouseEvent>
#include <QPointF>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>

#include <memory>

// A text field gives up the keyboard focus, and its blinking cursor, when the
// window is pressed outside its control; a press on the control keeps it.
class TextFocusTest : public QObject {
    Q_OBJECT

private:
    QQmlEngine engine_;
    std::unique_ptr<QQuickWindow> window_;
    QQuickItem* field_ = nullptr;

    void press(QPointF at) {
        QMouseEvent down(QEvent::MouseButtonPress, at, window_->mapToGlobal(at), Qt::LeftButton,
                         Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(window_.get(), &down);
        QMouseEvent up(QEvent::MouseButtonRelease, at, window_->mapToGlobal(at), Qt::LeftButton,
                       Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(window_.get(), &up);
    }

private slots:
    void init() {
        QQmlComponent component(&engine_);
        // A page holding a search box (a focus scope with a clear button
        // beside its text), a second field, and plain background.
        component.setData(R"(
import QtQuick
Window {
    width: 400
    height: 300
    visible: true
    FocusScope {
        objectName: "page"
        anchors.fill: parent
        focus: true
        FocusScope {
            objectName: "box"
            x: 10; y: 10; width: 200; height: 32
            focus: true
            TextInput { objectName: "field"; width: 160; height: 32; focus: true }
            Rectangle { objectName: "clear"; x: 168; width: 32; height: 32 }
        }
        TextInput { objectName: "other"; x: 10; y: 100; width: 200; height: 32 }
    }
}
)",
                          QUrl());
        window_.reset(qobject_cast<QQuickWindow*>(component.create()));
        QVERIFY2(window_, qPrintable(component.errorString()));
        QVERIFY(QTest::qWaitForWindowExposed(window_.get()));
        halo::app::TextFocusRelease::install(*window_);
        field_ = window_->findChild<QQuickItem*>(QStringLiteral("field"));
        QVERIFY(field_);
        field_->forceActiveFocus();
        QCOMPARE(window_->activeFocusItem(), field_);
    }

    void cleanup() {
        window_.reset();
        field_ = nullptr;
    }

    void keepsTheFocusForAPressOnItsOwnControl() {
        // The clear button lies outside the text, inside the search box.
        press(QPointF(180, 20));
        QCOMPARE(window_->activeFocusItem(), field_);
    }

    void releasesTheFocusForAPressOutside() {
        press(QPointF(300, 250));
        QVERIFY(!field_->hasActiveFocus());
        // The scope around the search box: the page.
        QCOMPARE(window_->activeFocusItem(), window_->findChild<QQuickItem*>(QStringLiteral("page")));
        // The field keeps its place in its scope, so focus coming back to
        // the search box lands in it again.
        QVERIFY(field_->hasFocus());
    }

    void letsAnotherFieldTakeTheFocus() {
        auto* const other = window_->findChild<QQuickItem*>(QStringLiteral("other"));
        QVERIFY(other);
        press(QPointF(50, 116));
        QCOMPARE(window_->activeFocusItem(), other);
    }

    void installsOnce() {
        halo::app::TextFocusRelease::install(*window_);
        QCOMPARE(window_->findChildren<halo::app::TextFocusRelease*>(Qt::FindDirectChildrenOnly).size(),
                 1);
    }
};

QTEST_MAIN(TextFocusTest)
#include "tst_text_focus.moc"
