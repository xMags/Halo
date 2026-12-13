#include "update/OldAppNotice.h"

#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

#include <atomic>
#include <chrono>
#include <memory>
#include <optional>

using halo::app::OldAppNotice;
using halo::core::Error;
using halo::core::ErrorKind;
using halo::core::Result;
using halo::platform::OldInstall;

namespace {

/// The system as the notice sees it: whether the old app is installed,
/// whether its uninstaller starts, and how often its data was cleaned.
struct FakeSystem {
    bool installed = true;
    bool uninstallStarts = true;
    bool cleanCompletes = true;
    int uninstallsStarted = 0;
    std::atomic<int> cleans = 0;

    OldAppNotice::Platform platform() {
        OldAppNotice::Platform hooks;
        hooks.find = [this]() -> std::optional<OldInstall> {
            if (!installed) {
                return std::nullopt;
            }
            return OldInstall{QStringLiteral("1.1.0"),
                              QStringLiteral("C:/Program Files/Halo/uninstall.exe")};
        };
        hooks.uninstall = [this](const OldInstall&) -> Result<void> {
            if (!uninstallStarts) {
                return std::unexpected(Error{ErrorKind::Cancelled, QStringLiteral("declined")});
            }
            ++uninstallsStarted;
            return {};
        };
        hooks.clean = [this]() {
            ++cleans;
            return cleanCompletes;
        };
        return hooks;
    }
};

const QString kUninstallKey = QStringLiteral("update/oldAppUninstalling");
constexpr OldAppNotice::Options kFast{std::chrono::milliseconds(20),
                                      std::chrono::milliseconds(400)};

}  // namespace

// The old app's downloads and data go only after an uninstall started here
// has removed it, and are retried until they are gone.
class OldAppNoticeTest : public QObject {
    Q_OBJECT

private slots:
    void init() {
        QVERIFY(dir_.isValid());
        settings_ = std::make_unique<QSettings>(dir_.filePath(QStringLiteral("settings.ini")),
                                                QSettings::IniFormat);
        settings_->clear();
    }

    void cleanup() { settings_.reset(); }

    void theAppIsAskedAboutOnce() {
        FakeSystem system;
        OldAppNotice notice(*settings_, system.platform(), kFast);
        QVERIFY(notice.present());
        QVERIFY(notice.shouldAsk());
        notice.markAsked();
        QVERIFY(!notice.shouldAsk());
        OldAppNotice later(*settings_, system.platform(), kFast);
        QVERIFY(!later.shouldAsk());
    }

    void itsDataGoesOnceTheUninstallRemovedIt() {
        FakeSystem system;
        OldAppNotice notice(*settings_, system.platform(), kFast);
        QSignalSpy cleaned(&notice, &OldAppNotice::cleanedUp);
        QVERIFY(notice.uninstall());
        QCOMPARE(system.uninstallsStarted, 1);
        QTest::qWait(60);
        QCOMPARE(system.cleans.load(), 0);  // still installed: nothing goes yet

        system.installed = false;
        QVERIFY(cleaned.wait(2000));
        QCOMPARE(cleaned.first().first().toBool(), true);
        QCOMPARE(system.cleans.load(), 1);
        QVERIFY(!notice.present());
        QVERIFY(!settings_->contains(kUninstallKey));
    }

    void aKeptAppKeepsItsData() {
        FakeSystem system;
        {
            OldAppNotice notice(*settings_, system.platform(), kFast);
            QVERIFY(notice.uninstall());
            QTRY_VERIFY_WITH_TIMEOUT(!settings_->contains(kUninstallKey), 2000);
        }
        system.installed = false;  // removed some other way, later
        OldAppNotice later(*settings_, system.platform(), kFast);
        QTest::qWait(60);
        QCOMPARE(system.cleans.load(), 0);
    }

    void aDeclinedUninstallChangesNothing() {
        FakeSystem system;
        system.uninstallStarts = false;
        OldAppNotice notice(*settings_, system.platform(), kFast);
        QVERIFY(!notice.uninstall());
        QVERIFY(!settings_->contains(kUninstallKey));
        system.installed = false;
        QTest::qWait(60);
        QCOMPARE(system.cleans.load(), 0);
    }

    void anUninstallThatFinishedAfterQuittingIsCleanedUpAtStart() {
        FakeSystem system;
        {
            OldAppNotice notice(*settings_, system.platform(), kFast);
            QVERIFY(notice.uninstall());
        }
        QVERIFY(settings_->contains(kUninstallKey));
        system.installed = false;
        OldAppNotice later(*settings_, system.platform(), kFast);
        QSignalSpy cleaned(&later, &OldAppNotice::cleanedUp);
        QVERIFY(cleaned.wait(2000));
        QCOMPARE(system.cleans.load(), 1);
        QVERIFY(!settings_->contains(kUninstallKey));
    }

    void anUninstallTheAppSurvivedIsForgottenAtStart() {
        FakeSystem system;
        settings_->setValue(kUninstallKey, true);
        OldAppNotice notice(*settings_, system.platform(), kFast);
        QVERIFY(!settings_->contains(kUninstallKey));
        QTest::qWait(60);
        QCOMPARE(system.cleans.load(), 0);
    }

    void filesInUseAreTriedAgainAtTheNextStart() {
        FakeSystem system;
        system.installed = false;
        system.cleanCompletes = false;
        settings_->setValue(kUninstallKey, true);
        {
            OldAppNotice notice(*settings_, system.platform(), kFast);
            QSignalSpy cleaned(&notice, &OldAppNotice::cleanedUp);
            QVERIFY(cleaned.wait(2000));
            QCOMPARE(cleaned.first().first().toBool(), false);
            QVERIFY(settings_->contains(kUninstallKey));
        }
        system.cleanCompletes = true;
        OldAppNotice later(*settings_, system.platform(), kFast);
        QSignalSpy cleaned(&later, &OldAppNotice::cleanedUp);
        QVERIFY(cleaned.wait(2000));
        QCOMPARE(system.cleans.load(), 2);
        QVERIFY(!settings_->contains(kUninstallKey));
    }

    void quittingDuringACleanUpWaitsForIt() {
        FakeSystem system;
        system.installed = false;
        settings_->setValue(kUninstallKey, true);
        std::atomic<bool> finished = false;
        OldAppNotice::Platform hooks = system.platform();
        hooks.clean = [&finished]() {
            QThread::msleep(100);
            finished = true;
            return true;
        };
        {
            OldAppNotice notice(*settings_, std::move(hooks), kFast);
            QVERIFY(notice.cleaning());
        }
        QVERIFY(finished.load());
    }

private:
    QTemporaryDir dir_;
    std::unique_ptr<QSettings> settings_;
};

QTEST_GUILESS_MAIN(OldAppNoticeTest)
#include "tst_old_app_notice.moc"
