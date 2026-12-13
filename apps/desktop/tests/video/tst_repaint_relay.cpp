#include "render/RepaintRelay.h"

#include <QCoreApplication>
#include <QQuickItem>
#include <QSignalSpy>
#include <QtTest>

#include <atomic>
#include <memory>
#include <thread>

namespace {

/// Counts the queued calls delivered to the object it watches.
class CallCounter : public QObject {
public:
    int calls = 0;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event->type() == QEvent::MetaCall) {
            ++calls;
        }
        return QObject::eventFilter(watched, event);
    }
};

}  // namespace

class RepaintRelayTest : public QObject {
    Q_OBJECT

private slots:
    void aRequestFromAnotherThreadReachesTheItem();
    void requestsAfterDetachReachNothing();
    void aDestroyedItemIsNeverReached();
};

void RepaintRelayTest::aRequestFromAnotherThreadReachesTheItem() {
    auto item = std::make_unique<QQuickItem>();
    CallCounter counter;
    item->installEventFilter(&counter);
    auto relay = std::make_shared<halo::video::RepaintRelay>(item.get());
    std::thread caller([&relay] { relay->request(); });
    caller.join();
    // Queued to the item's thread: nothing ran on mpv's thread.
    QCOMPARE(counter.calls, 0);
    QCoreApplication::processEvents();
    QCOMPARE(counter.calls, 1);
    relay->detach();
}

void RepaintRelayTest::requestsAfterDetachReachNothing() {
    auto item = std::make_unique<QQuickItem>();
    CallCounter counter;
    item->installEventFilter(&counter);
    QSignalSpy destroyed(item.get(), &QObject::destroyed);
    auto relay = std::make_shared<halo::video::RepaintRelay>(item.get());
    relay->detach();
    std::thread caller([&relay] {
        for (int i = 0; i < 1000; ++i) {
            relay->request();
        }
    });
    caller.join();
    QCoreApplication::processEvents();
    QCOMPARE(counter.calls, 0);
    item.reset();
    QCOMPARE(destroyed.count(), 1);
}

void RepaintRelayTest::aDestroyedItemIsNeverReached() {
    // The item's destructor detaches while mpv's thread keeps calling, as
    // when the scene graph has not deleted the node (and its render context)
    // yet.
    auto item = std::make_unique<QQuickItem>();
    auto relay = std::make_shared<halo::video::RepaintRelay>(item.get());
    std::atomic_bool stop{false};
    std::thread caller([&relay, &stop] {
        while (!stop.load()) {
            relay->request();
        }
    });
    QTest::qWait(20);
    relay->detach();
    item.reset();
    QTest::qWait(20);
    stop = true;
    caller.join();
    QCoreApplication::processEvents();
}

QTEST_MAIN(RepaintRelayTest)
#include "tst_repaint_relay.moc"
