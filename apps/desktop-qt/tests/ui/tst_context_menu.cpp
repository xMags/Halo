#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>

#include <memory>

// The right-click menu is driven from the keyboard: opened by key, its first
// row has focus, and the arrows move between rows, past separators.
class ContextMenuTest : public QObject {
    Q_OBJECT

private:
    QQmlEngine engine_;
    std::unique_ptr<QQuickWindow> window_;

    /// The label of the row that has focus; empty when none has.
    [[nodiscard]] QString focusedRow() const {
        const QQuickItem* const focused = window_->activeFocusItem();
        return focused != nullptr ? focused->property("text").toString() : QString();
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
    ContextMenu {
        objectName: "menu"
    }
}
)",
                          QUrl());
        window_.reset(qobject_cast<QQuickWindow*>(component.create()));
        QVERIFY2(window_, qPrintable(component.errorString()));
        QVERIFY(QTest::qWaitForWindowExposed(window_.get()));
        window_->requestActivate();
    }

    void cleanup() { window_.reset(); }

    void theArrowsMoveBetweenRowsOfAMenuOpenedByKey() {
        QObject* const menu = window_->findChild<QObject*>(QStringLiteral("menu"));
        QVERIFY(menu != nullptr);
        const QVariantList entries{
            QVariantMap{{QStringLiteral("label"), QStringLiteral("Play")}},
            QVariantMap{{QStringLiteral("separator"), true}},
            QVariantMap{{QStringLiteral("label"), QStringLiteral("Show in folder")}},
            QVariantMap{{QStringLiteral("label"), QStringLiteral("Delete")}},
        };
        QVERIFY(QMetaObject::invokeMethod(menu, "openAt", Q_ARG(QVariant, 20), Q_ARG(QVariant, 20),
                                          Q_ARG(QVariant, entries), Q_ARG(QVariant, true)));
        QTRY_COMPARE(focusedRow(), QStringLiteral("Play"));
        QTest::keyClick(window_.get(), Qt::Key_Down);
        QCOMPARE(focusedRow(), QStringLiteral("Show in folder"));
        QTest::keyClick(window_.get(), Qt::Key_End);
        QCOMPARE(focusedRow(), QStringLiteral("Delete"));
        QTest::keyClick(window_.get(), Qt::Key_Down);
        QCOMPARE(focusedRow(), QStringLiteral("Play"));
        QTest::keyClick(window_.get(), Qt::Key_Up);
        QCOMPARE(focusedRow(), QStringLiteral("Delete"));
    }
};

QTEST_MAIN(ContextMenuTest)
#include "tst_context_menu.moc"
