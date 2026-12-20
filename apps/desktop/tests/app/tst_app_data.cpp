#include "FakeBrowser.h"
#include "FakeTransport.h"
#include "models/AppData.h"
#include "models/HistoryModel.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTimer>
#include <QTest>

#include <algorithm>
#include <optional>

using halo::app::AppData;
using halo::app::HistoryModel;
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

/// A credential store that cannot be read: the system service refused.
class UnreadableStore final : public halo::core::SecretStore {
public:
    [[nodiscard]] bool persistent() const override { return true; }
    void read(const QString&, halo::core::Reply<std::optional<QByteArray>> reply) override {
        QTimer::singleShot(0, [reply = std::move(reply)] {
            reply(std::unexpected(halo::core::Error{halo::core::ErrorKind::Storage, u"refused"_s}));
        });
    }
    void write(const QString&, const QByteArray&,
               halo::core::Reply<std::monostate> reply) override {
        QTimer::singleShot(0, [reply = std::move(reply)] { reply(std::monostate{}); });
    }
    void remove(const QString&, halo::core::Reply<std::monostate> reply) override {
        QTimer::singleShot(0, [reply = std::move(reply)] { reply(std::monostate{}); });
    }
};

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
        // Answers still on their way reach their readers while they exist.
        QTest::qWait(50);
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
        QTest::qWait(50);
    }

    // A start that cannot read the saved session keeps it for the next start,
    // and the progress waiting to reach that account with it. A sign-in from
    // the sign-in page may be another account: it does not get that progress.
    void unsentProgressOutlivesAnUnreadableSession() {
        const auto transport = std::make_shared<FakeTransport>();
        transport->fallback = [](const halo::core::HttpRequest&) {
            return FakeTransport::networkFailure();
        };
        FakeBrowser browser;
        SessionManager manager(
            {u"https://halo.test"_s, transport, std::make_shared<UnreadableStore>(), &browser, {}});
        QSettings settings(dir_.filePath(u"data4.ini"_s), QSettings::IniFormat);
        AppData data(manager, settings);
        data.outbox.stage({row(u"a"_s)});
        bool restored = true;
        bool answered = false;
        manager.restore([&](halo::core::Result<bool> found) {
            restored = found && *found;
            answered = true;
        });
        QTRY_VERIFY(answered);
        QVERIFY(!restored);
        QCOMPARE(manager.state(), SessionManager::State::SignedOut);
        QCOMPARE(data.outbox.pending().size(), 1);

        manager.activate(SessionManager::Kind::Local);
        QVERIFY(data.outbox.pending().isEmpty());
        manager.signOut();
        QTest::qWait(50);
    }

    // Progress that names its account waits through a sign-in from the
    // sign-in page until the server says who signed in: kept and sent for the
    // same account, dropped for another.
    void keptProgressReachesTheSameAccountOnly() {
        constexpr qint64 now = 1'800'000'000'000;
        const auto transport = std::make_shared<FakeTransport>();
        transport->fallback = [](const halo::core::HttpRequest&) {
            return FakeTransport::networkFailure();
        };
        const auto sends = [&transport] {
            return std::ranges::count_if(transport->requests, [](const auto& request) {
                return request.method == "PUT" && request.url.path().endsWith(u"/watch-state"_s);
            });
        };
        // A sign-in with username and password, as from the sign-in page.
        const auto signIn = [&transport](SessionManager& manager) {
            transport->queue.push_back(FakeTransport::json(
                200, {{u"token"_s, u"t1"_s}, {u"expiresAt"_s, static_cast<double>(now + 86'400'000)}}));
            std::optional<bool> signedIn;
            manager.local().signIn(u"https://halo.test"_s, u"admin"_s, u"pw"_s,
                                   [&signedIn](auto done) { signedIn = done.has_value(); });
            const bool ok = QTest::qWaitFor([&] { return signedIn.has_value(); }, 3000) && *signedIn;
            manager.activate(SessionManager::Kind::Local);
            return ok;
        };
        const QString file = dir_.filePath(u"data5.ini"_s);
        FakeBrowser browser;
        {
            // An earlier run, signed in as u1, left progress unsent.
            SessionManager manager({u"https://halo.test"_s, transport,
                                    std::make_shared<MemorySecretStore>(), &browser,
                                    [] { return now; }});
            QSettings settings(file, QSettings::IniFormat);
            AppData data(manager, settings);
            QVERIFY(signIn(manager));
            manager.setAccountId(u"u1"_s);
            QVERIFY(!data.outbox.owner().isEmpty());
            data.outbox.stage({row(u"a"_s)});
            QTest::qWait(50);
        }
        // The same account: kept, and sent (the send fails here, so it
        // stays). Then another account: dropped, never sent.
        for (const bool same : {true, false}) {
            SessionManager manager({u"https://halo.test"_s, transport,
                                    std::make_shared<UnreadableStore>(), &browser,
                                    [] { return now; }});
            QSettings settings(file, QSettings::IniFormat);
            AppData data(manager, settings);
            bool answered = false;
            manager.restore([&answered](halo::core::Result<bool>) { answered = true; });
            QTRY_VERIFY(answered);
            QCOMPARE(manager.state(), SessionManager::State::SignedOut);
            // Signed in again from the page: nothing goes out until the
            // account is known.
            const auto before = sends();
            QVERIFY(signIn(manager));
            QCOMPARE(data.outbox.pending().size(), 1);
            QTest::qWait(50);
            QCOMPARE(sends(), before);
            manager.setAccountId(same ? u"u1"_s : u"u2"_s);
            QTest::qWait(50);
            QCOMPARE(data.outbox.pending().size(), same ? 1 : 0);
            QCOMPARE(sends() > before, same);
            QTest::qWait(50);
        }
    }

    // One account's "Clear history" still under way when it signs out is let
    // go: the next account neither waits for it nor hears how it ended.
    void aRemovalUnderWayEndsWithItsAccount() {
        const auto transport = std::make_shared<FakeTransport>();
        transport->fallback = [](const halo::core::HttpRequest& request) {
            const QJsonArray rows{QJsonObject{{u"videoId"_s, u"a"_s},
                                              {u"itemId"_s, u"movie:a"_s},
                                              {u"positionSec"_s, 10},
                                              {u"durationSec"_s, 3000},
                                              {u"watched"_s, false},
                                              {u"updatedAt"_s, 100}}};
            return request.url.path().endsWith(u"/watch-state"_s)
                       ? FakeTransport::text(200, QJsonDocument(rows).toJson())
                       : FakeTransport::text(404, {});
        };
        FakeBrowser browser;
        SessionManager manager({u"https://halo.test"_s, transport,
                                std::make_shared<MemorySecretStore>(), &browser, {}});
        QSettings settings(dir_.filePath(u"data3.ini"_s), QSettings::IniFormat);
        AppData data(manager, settings);
        HistoryModel history(data);
        QSignalSpy failed(&history, &HistoryModel::removalFailed);
        manager.activate(SessionManager::Kind::Local);
        QTRY_VERIFY(data.watchStates.loaded());

        transport->hold = true;
        history.clear();
        QVERIFY(history.busy());
        manager.signOut();
        QVERIFY(!history.busy());

        manager.activate(SessionManager::Kind::Local);
        transport->release();
        QTest::qWait(50);
        QVERIFY(failed.isEmpty());
        QVERIFY(!history.busy());
        // The second account's own reads answer before their readers go.
        manager.signOut();
        QTest::qWait(50);
    }

    // Progress reported while the player covers the pages does not rebuild
    // History; one rebuild catches up when the player closes.
    void aHeldHistoryRebuildsOnceReleased() {
        const auto transport = std::make_shared<FakeTransport>();
        transport->fallback = [](const halo::core::HttpRequest& request) {
            return request.method == "PUT" ? FakeTransport::text(200, request.body)
                                           : FakeTransport::text(200, "[]");
        };
        FakeBrowser browser;
        SessionManager manager({u"https://halo.test"_s, transport,
                                std::make_shared<MemorySecretStore>(), &browser, {}});
        QSettings settings(dir_.filePath(u"data4.ini"_s), QSettings::IniFormat);
        AppData data(manager, settings);
        HistoryModel history(data);
        manager.activate(SessionManager::Kind::Local);
        QTRY_VERIFY(data.watchStates.loaded());
        QTest::qWait(20);

        QSignalSpy rebuilt(&history, &HistoryModel::groupsChanged);
        history.setHeld(true);
        data.reportWatchStates({row(u"a"_s)});
        QTRY_VERIFY(data.watchStates.forVideo(u"a"_s).has_value());
        QTest::qWait(50);
        QCOMPARE(rebuilt.count(), 0);

        history.setHeld(false);
        QTRY_COMPARE(rebuilt.count(), 1);
        QTest::qWait(50);
        QCOMPARE(rebuilt.count(), 1);
        manager.signOut();
        QTest::qWait(50);
    }
};

QTEST_GUILESS_MAIN(AppDataTest)
#include "tst_app_data.moc"
