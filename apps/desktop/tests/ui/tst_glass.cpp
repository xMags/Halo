#include <QPointF>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>

#include <memory>

// Glass frosts the part of its backdrop that lies under it, wherever the
// glass has been moved to: by the layout above it, by a scroll, or by an
// ancestor, not only by its own position or `tracking`.
class GlassTest : public QObject {
    Q_OBJECT

private:
    QQmlEngine engine_;
    std::unique_ptr<QQuickWindow> window_;
    QQuickItem* glass_ = nullptr;

    [[nodiscard]] QPointF origin() const { return glass_->property("origin").toPointF(); }

    [[nodiscard]] QQuickItem* item(const char* name) const {
        return window_->findChild<QQuickItem*>(QString::fromLatin1(name));
    }

private slots:
    void init() {
        QQmlComponent component(&engine_);
        component.setData(R"(
import QtQuick
import Halo.Ui
Window {
    width: 600
    height: 400
    visible: true
    Rectangle {
        id: backdrop
        anchors.fill: parent
        color: "teal"
    }
    Flickable {
        objectName: "scroller"
        anchors.fill: parent
        contentHeight: 1200
        Column {
            objectName: "column"
            x: 20
            Item {
                objectName: "spacer"
                width: 10
                height: 100
            }
            Glass {
                objectName: "glass"
                width: 300
                height: 200
                backdrop: backdrop
            }
        }
    }
    // Slid by a transform, which only `tracking` reports.
    Item {
        y: 200
        transform: Translate { id: slide; objectName: "slide" }
        Glass {
            objectName: "slidGlass"
            width: 100
            height: 50
            backdrop: backdrop
            tracking: slide.y
        }
    }
}
)",
                          QUrl());
        window_.reset(qobject_cast<QQuickWindow*>(component.create()));
        QVERIFY2(window_, qPrintable(component.errorString()));
        QVERIFY(QTest::qWaitForWindowExposed(window_.get()));
        glass_ = item("glass");
        QVERIFY(glass_ != nullptr);
    }

    void cleanup() { window_.reset(); }

    void startsWhereItIs() { QCOMPARE(origin(), QPointF(20, 100)); }

    void followsTheLayoutAboveIt() {
        item("spacer")->setHeight(300);
        QTRY_COMPARE(origin(), QPointF(20, 300));
    }

    void followsAMovedAncestor() {
        item("column")->setX(80);
        QTRY_COMPARE(origin(), QPointF(80, 100));
    }

    void followsAScrollWithoutTracking() {
        item("scroller")->setProperty("contentY", 60);
        QTRY_COMPARE(origin(), QPointF(20, 40));
    }

    void followsATrackedTransform() {
        QQuickItem* const slid = item("slidGlass");
        QVERIFY(slid != nullptr);
        QCOMPARE(slid->property("origin").toPointF(), QPointF(0, 200));
        window_->findChild<QObject*>(QStringLiteral("slide"))->setProperty("y", 30);
        QTRY_COMPARE(slid->property("origin").toPointF(), QPointF(0, 230));
    }

    // A glass given a FrostLayer of its own backdrop draws from it rather than
    // blurring a copy of its own; one that must frost for itself (tinted, on
    // a ground, or over another backdrop) keeps its own copy.
    void drawsFromASharedFrost() {
        QQmlComponent component(&engine_);
        component.setData(R"(
import QtQuick
import Halo.Ui
Window {
    width: 600
    height: 400
    visible: true
    Rectangle {
        id: backdrop
        anchors.fill: parent
        color: "teal"
    }
    Rectangle {
        id: other
        anchors.fill: parent
        color: "navy"
    }
    FrostLayer {
        id: frost
        backdrop: backdrop
    }
    Glass { objectName: "shared"; width: 100; height: 50; backdrop: backdrop; frost: frost }
    Glass { objectName: "tinted"; width: 100; height: 50; backdrop: backdrop; frost: frost; tinted: true }
    Glass { objectName: "grounded"; width: 100; height: 50; backdrop: backdrop; frost: frost; ground: "black" }
    Glass { objectName: "elsewhere"; width: 100; height: 50; backdrop: other; frost: frost }
    Glass { objectName: "alone"; width: 100; height: 50; backdrop: backdrop }
}
)",
                          QUrl());
        std::unique_ptr<QQuickWindow> window(qobject_cast<QQuickWindow*>(component.create()));
        QVERIFY2(window, qPrintable(component.errorString()));
        QVERIFY(QTest::qWaitForWindowExposed(window.get()));
        const auto shared = [&window](const char* name) {
            const QQuickItem* const glass = window->findChild<QQuickItem*>(QString::fromLatin1(name));
            return glass != nullptr ? glass->property("sharedFrost").toBool() : false;
        };
#if defined(Q_OS_WIN) || defined(Q_OS_LINUX)
        QVERIFY(shared("shared"));
#else
        // The shader is built on Windows and Linux only; elsewhere every
        // glass frosts for itself.
        QVERIFY(!shared("shared"));
#endif
        QVERIFY(!shared("tinted"));
        QVERIFY(!shared("grounded"));
        QVERIFY(!shared("elsewhere"));
        QVERIFY(!shared("alone"));
    }
};

QTEST_MAIN(GlassTest)
#include "tst_glass.moc"
