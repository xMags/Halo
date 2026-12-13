#include "instance/Activation.h"
#include "instance/InstanceGuard.h"

#include <QCoreApplication>
#include <QSignalSpy>
#include <QTest>

#include <memory>
#include <thread>

using namespace halo::platform;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

/// A name no other test run shares.
QString uniqueName(const QString& stem) {
    return u"halo-test-%1-%2"_s.arg(stem).arg(QCoreApplication::applicationPid());
}

}  // namespace

class InstanceTest : public QObject {
    Q_OBJECT

private slots:
    void theFirstClaimOwnsItAndASecondFindsItHeld() {
        const QString name = uniqueName(u"guard"_s);
        InstanceGuard first(name);
        InstanceGuard second(name);
        QVERIFY(first.claim() == InstanceGuard::Claim::Owned);
        QVERIFY(second.claim() == InstanceGuard::Claim::HeldElsewhere);
    }

#ifdef Q_OS_WIN
    // A restart's predecessor holds the claim and then ends (here a thread
    // that ends, which abandons the mutex the way a process does).
    void aRestartTakesTheClaimOnceItsPredecessorEnds() {
        const QString name = uniqueName(u"restart"_s);
        auto holder = std::make_shared<InstanceGuard>(name);
        std::atomic<bool> claimed{false};
        std::thread thread([&] {
            QVERIFY(holder->claim() == InstanceGuard::Claim::Owned);
            claimed = true;
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
        });
        QTRY_VERIFY(claimed.load());
        InstanceGuard restart(name);
        QVERIFY(restart.claim() == InstanceGuard::Claim::HeldElsewhere);
        QVERIFY(restart.claim(std::chrono::milliseconds(5000)) == InstanceGuard::Claim::Owned);
        thread.join();
    }
#endif

    void aSecondLaunchTellsTheRunningOneToComeForward() {
        const QString name = uniqueName(u"activation"_s);
        ActivationServer server(name);
        QVERIFY(server.listen());
        QSignalSpy spy(&server, &ActivationServer::activationRequested);
        // The notice is sent from a thread, as a separate process would.
        bool sent = false;
        std::thread thread([&] { sent = ActivationServer::notify(name); });
        QTRY_COMPARE(spy.count(), 1);
        thread.join();
        QVERIFY(sent);
    }

    void noticeToNobodyFailsQuickly() {
        QVERIFY(!ActivationServer::notify(uniqueName(u"nobody"_s), 300));
    }
};

QTEST_MAIN(InstanceTest)
#include "tst_instance.moc"
