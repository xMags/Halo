#include "FakeBrowser.h"
#include "FakeTransport.h"
#include "models/AppData.h"

#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>

using halo::app::AppData;
using halo::core::MemorySecretStore;
using halo::core::SessionManager;
using halo::core::WatchState;
using halo::testing::FakeBrowser;
using halo::testing::FakeTransport;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

WatchState row(const QString& videoId) {
    WatchState state;
    state.videoId = videoId;
    state.itemId = u"movie:"_s + videoId;
    state.positionSec = 10;
    state.durationSec = 3000;
    state.updatedAt = 100;
    return state;
}

}  // namespace

class AppDataTest : public QObject {
    Q_OBJECT

private:
    QTemporaryDir dir_;

private slots:
    void initTestCase() { QVERIFY(dir_.isValid()); }

    void theAccountEndsBeforeItsDataIsForgotten() {
        const auto transport = std::make_shared<FakeTransport>();
        FakeBrowser browser;
        SessionManager manager({u"https://halo.test"_s, transport,
                                std::make_shared<MemorySecretStore>(), &browser, {}});
        QSettings settings(dir_.filePath(u"data.ini"_s), QSettings::IniFormat);
        AppData data(manager, settings);
        manager.activate(SessionManager::Kind::Local);
        data.outbox.stage({row(u"a"_s)});

        // What playback does as the account ends: its last position is staged
        // while the outbox still belongs to that account.
        int ended = 0;
        QStringList pendingThen;
        connect(&data, &AppData::accountEnding, this, [&] {
            ++ended;
            for (const WatchState& state : data.outbox.pending()) {
                pendingThen.append(state.videoId);
            }
            data.outbox.stage({row(u"b"_s)});
        });
        manager.signOut();

        QCOMPARE(ended, 1);
        QCOMPARE(pendingThen, QStringList{u"a"_s});
        // Nothing of that account is left for whoever signs in next.
        QVERIFY(data.outbox.pending().isEmpty());
    }

    // What playback reports as the account ends still reaches that account.
    void theLastPositionIsSentBeforeTheClientGoes() {
        const auto transport = std::make_shared<FakeTransport>();
        transport->fallback = [](const halo::core::HttpRequest& request) {
            return FakeTransport::text(200, request.body);
        };
        FakeBrowser browser;
        SessionManager manager({u"https://halo.test"_s, transport,
                                std::make_shared<MemorySecretStore>(), &browser, {}});
        QSettings settings(dir_.filePath(u"data2.ini"_s), QSettings::IniFormat);
        AppData data(manager, settings);
        manager.activate(SessionManager::Kind::Local);
        int ended = 0;
        connect(&data, &AppData::accountEnding, this, [&] {
            ++ended;
            data.reportWatchStates({row(u"last"_s)});
        });
        const std::size_t before = transport->requests.size();
        manager.signOut();
        QCOMPARE(ended, 1);
        QTRY_VERIFY(std::ranges::any_of(
            transport->requests.begin() + static_cast<std::ptrdiff_t>(before),
            transport->requests.end(), [](const halo::core::HttpRequest& request) {
                return request.method == "PUT" && request.body.contains("\"last\"");
            }));
    }
};

QTEST_GUILESS_MAIN(AppDataTest)
#include "tst_app_data.moc"
