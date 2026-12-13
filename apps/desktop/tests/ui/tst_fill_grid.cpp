#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>

#include <memory>

// A fill-width grid's columns share the whole row, and share it again when
// the window is resized.
class FillGridTest : public QObject {
    Q_OBJECT

private:
    QQmlEngine engine_;
    std::unique_ptr<QQuickWindow> window_;
    QQuickItem* grid_ = nullptr;

    /// Each cell is cut to whole pixels, so a row may fall short of the
    /// grid by up to a pixel a column.
    [[nodiscard]] int columns() const { return grid_->property("columns").toInt(); }

    /// The row's width as the grid lays it out: its columns and the gaps
    /// between them.
    [[nodiscard]] double rowWidth() const {
        const int columns = grid_->property("columns").toInt();
        const double item = grid_->property("itemWidth").toDouble();
        const double gap = grid_->property("columnGap").toDouble();
        return columns * item + (columns - 1) * gap;
    }

private slots:
    void init() {
        QQmlComponent component(&engine_);
        component.setData(R"(
import QtQuick
import Halo.App
import Halo.Ui
Window {
    width: 1000
    height: 600
    visible: true
    FillGrid {
        objectName: "grid"
        anchors.fill: parent
        anchors.leftMargin: 40
        anchors.rightMargin: 40
        scrollBarRoom: 40
        minimumCellWidth: 200
        columnGap: 14
        rowGap: 20
        itemHeight: 300
        model: 60
        delegate: Rectangle {
            width: 200
            height: 300
            color: "teal"
        }
    }
}
)",
                          QUrl());
        window_.reset(qobject_cast<QQuickWindow*>(component.create()));
        QVERIFY2(window_, qPrintable(component.errorString()));
        QVERIFY(QTest::qWaitForWindowExposed(window_.get()));
        grid_ = window_->findChild<QQuickItem*>(QStringLiteral("grid"));
        QVERIFY(grid_ != nullptr);
    }

    void cleanup() { window_.reset(); }

    void fillsTheRowAndRefillsItOnResize() {
        QCOMPARE(grid_->width(), 920.0);
        QVERIFY2(rowWidth() > 920.0 - columns() && rowWidth() <= 920.0, qPrintable(QString::number(rowWidth())));
        window_->resize(1600, 600);
        QTRY_COMPARE(grid_->width(), 1520.0);
        QVERIFY2(rowWidth() > 1520.0 - columns() && rowWidth() <= 1520.0, qPrintable(QString::number(rowWidth())));
        const auto* view = grid_->property("view").value<QQuickItem*>();
        QVERIFY(view != nullptr);
        QVERIFY2(view->width() >= 1520.0, qPrintable(QString::number(view->width())));
    }

    // At a fractional scale a cell is a fraction of a pixel wide, and the
    // view must still fit every column the grid planned: one short leaves
    // a column's width empty at the right.
    void fitsEveryPlannedColumnAtEveryWidth() {
        auto* view = grid_->property("view").value<QQuickItem*>();
        QVERIFY(view != nullptr);
        for (int width = 700; width <= 2000; ++width) {
            window_->resize(width, 600);
            QTRY_COMPARE(grid_->width(), width - 80.0);
            const int planned = columns();
            QQuickItem* first = nullptr;
            QQuickItem* last = nullptr;
            QMetaObject::invokeMethod(view, "forceLayout");
            QMetaObject::invokeMethod(view, "itemAtIndex", Q_RETURN_ARG(QQuickItem*, first), Q_ARG(int, 0));
            QMetaObject::invokeMethod(view, "itemAtIndex", Q_RETURN_ARG(QQuickItem*, last),
                                      Q_ARG(int, planned - 1));
            QVERIFY(first != nullptr && last != nullptr);
            QVERIFY2(qFuzzyCompare(first->y() + 1, last->y() + 1),
                     qPrintable(QStringLiteral("width %1: %2 columns planned, fewer laid out").arg(width).arg(planned)));
        }
    }
};

int main(int argc, char** argv) {
    // A fractional scale, as on a 125% display.
    qputenv("QT_SCALE_FACTOR", "1.25");
    QGuiApplication app(argc, argv);
    FillGridTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_fill_grid.moc"
