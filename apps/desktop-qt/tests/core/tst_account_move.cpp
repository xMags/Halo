#include "FakeTransport.h"
#include "RouteTransport.h"
#include "auth/DefaultAddons.h"
#include "device/AccountMove.h"
#include "device/DeviceBackend.h"
#include "device/DeviceStore.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTest>

using namespace halo::core;
using namespace halo::core::device;
using halo::testing::FakeTransport;
using halo::testing::RouteTransport;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

class MarkerProtector final : public downloads::DataProtector {
public:
    std::optional<QByteArray> protect(QByteArrayView plain) const override {
        return QByteArray("SEALED:") + plain.toByteArray();
    }
    std::optional<QByteArray> unprotect(QByteArrayView sealed) const override {
        return sealed.startsWith("SEALED:") ? std::optional<QByteArray>(sealed.sliced(7).toByteArray())
                                            : std::nullopt;
    }
};

template <typename T, typename Start>
Result<T> run(Start start) {
    std::optional<Result<T>> result;
    start([&result](Result<T> answer) { result.emplace(std::move(answer)); });
    static_cast<void>(QTest::qWaitFor([&result] { return result.has_value(); }, 5000));
    return std::move(result).value();
}

QJsonObject manifest(const QString& name) {
    return QJsonObject{{u"id"_s, name},
                       {u"version"_s, u"1"_s},
                       {u"name"_s, name},
                       {u"resources"_s, QJsonArray()},
                       {u"types"_s, QJsonArray()},
                       {u"catalogs"_s, QJsonArray()}};
}

AddonEntry addon(const QString& url, const QString& name, bool hidden = false) {
    AddonEntry entry;
    entry.id = u"id:"_s + name;
    entry.transportUrl = url;
    entry.manifest = manifest(name);
    entry.hideCatalogs = hidden;
    return entry;
}

QJsonObject entryJson(const QString& url, int position) {
    return QJsonObject{{u"id"_s, u"id:"_s + url},
                       {u"transportUrl"_s, url},
                       {u"manifest"_s, manifest(url)},
                       {u"position"_s, position}};
}

/// The account's side: a scripted Halo server that records what it was sent.
struct FakeAccount {
    QStringList calls;
    QStringList own;
    QJsonObject settings{{u"value"_s, QJsonObject()}, {u"updatedAt"_s, 0}};
    /// URLs whose manifest "does not load" (400), and ones that hit a network failure.
    QStringList refused;
    QStringList unreachable;
    std::shared_ptr<FakeTransport> transport = std::make_shared<FakeTransport>();
    HaloClient client{{u"https://halo.test"_s, transport, nullptr, nullptr}};

    FakeAccount() {
        transport->fallback = [this](const HttpRequest& request) -> Result<HttpResponse> {
            const QString path = request.url.path();
            const QJsonDocument body = QJsonDocument::fromJson(request.body);
            if (request.method == "PUT" && path == u"/library"_s) {
                calls.append(u"library:%1"_s.arg(body.array().size()));
                return FakeTransport::text(200, request.body);
            }
            if (request.method == "PUT" && path == u"/watch-state"_s) {
                calls.append(u"watch:%1"_s.arg(body.array().size()));
                return FakeTransport::text(200, request.body);
            }
            if (request.method == "GET" && path == u"/settings"_s) {
                return FakeTransport::json(200, settings);
            }
            if (request.method == "PUT" && path == u"/settings"_s) {
                calls.append(u"settings:%1"_s.arg(body.object().value(u"updatedAt"_s).toInteger()));
                settings = body.object();
                return FakeTransport::json(200, settings);
            }
            if (request.method == "GET" && path == u"/addons"_s) {
                return FakeTransport::json(200, {{u"global"_s, QJsonArray()}, {u"user"_s, listed()}});
            }
            if (request.method == "PUT" && path == u"/addons"_s) {
                const QJsonArray urls = body.array();
                calls.append(u"addons:%1"_s.arg(urls.size()));
                const QString added = urls.last().toString();
                if (refused.contains(added)) {
                    return FakeTransport::json(400, {{u"error"_s, u"could not fetch a valid manifest"_s}});
                }
                if (unreachable.contains(added)) {
                    return FakeTransport::networkFailure();
                }
                own.clear();
                for (const QJsonValue& url : urls) {
                    own.append(url.toString());
                }
                return FakeTransport::text(200, QJsonDocument(listed()).toJson());
            }
            if (request.method == "PATCH" && path.startsWith(u"/addons/"_s)) {
                calls.append(u"patch:%1:%2"_s.arg(QUrl::fromPercentEncoding(path.mid(8).toUtf8()))
                                 .arg(body.object().value(u"hideCatalogs"_s).toBool() ? u"true"_s
                                                                                       : u"false"_s));
                return FakeTransport::text(204, {});
            }
            return FakeTransport::text(404, "{}");
        };
    }

    [[nodiscard]] QJsonArray listed() const {
        QJsonArray list;
        for (const QString& url : own) {
            list.append(entryJson(url, static_cast<int>(list.size())));
        }
        return list;
    }
};

/// This PC's side: a device backend over a temporary folder.
struct FakeDevice {
    QTemporaryDir dir;
    MarkerProtector protector;
    DeviceStore store{dir.path(), &protector};
    std::unique_ptr<DeviceBackend> backend;

    FakeDevice() {
        static_cast<void>(run<std::monostate>([&](auto reply) { store.open(reply); }));
        backend = std::make_unique<DeviceBackend>(
            DeviceBackend::Options{&store, std::make_shared<RouteTransport>(), 2000, {}, {}, {}, {}});
    }

    void setAddons(const QList<AddonEntry>& addons) {
        QJsonArray list;
        for (const AddonEntry& entry : addons) {
            list.append(QJsonObject{{u"id"_s, entry.id},
                                    {u"transportUrl"_s, entry.transportUrl.value_or(QString())},
                                    {u"manifest"_s, entry.manifest},
                                    {u"hideCatalogs"_s, entry.hideCatalogs},
                                    {u"addedAt"_s, 1}});
        }
        QVERIFY(store.write(DeviceCollection::Addons,
                            QJsonObject{{u"version"_s, 1}, {u"addons"_s, list}})
                    .has_value());
    }
};

QList<LibraryItem> library(int count) {
    QList<LibraryItem> items;
    for (int i = 0; i < count; ++i) {
        items.append(LibraryItem{u"movie:tt%1"_s.arg(i), u"movie"_s, u"M%1"_s.arg(i), std::nullopt,
                                 1, std::nullopt, 1});
    }
    return items;
}

}  // namespace

class AccountMoveTest : public QObject {
    Q_OBJECT

private slots:
    void onlyAddonsAddedOnThisPcMove() {
        const QStringList builtIn = defaultAddonUrls();
        const QList<AddonEntry> device{
            addon(builtIn.at(0), u"Cinemeta"_s),
            addon(u"https://a.test/manifest.json"_s, u"A"_s, true),
            addon(builtIn.at(1), u"OpenSubtitles"_s),
            addon(u"https://b.test/manifest.json"_s, u"B"_s),
        };
        const QList<AddonMove> moves =
            addonsToMove(device, {addon(u"https://b.test/manifest.json"_s, u"B"_s)});
        QCOMPARE(moves.size(), 1);
        QCOMPARE(moves.at(0).transportUrl, u"https://a.test/manifest.json"_s);
        QCOMPARE(moves.at(0).name, u"A"_s);
        QVERIFY(moves.at(0).hideCatalogs);
    }

    void settingsMoveOnlyToAnAccountThatNeverSavedAny() {
        QVERIFY(shouldMoveSettings({{}, 5}, {{}, 0}));
        QVERIFY(!shouldMoveSettings({{}, 5}, {{}, 1}));
        QVERIFY(!shouldMoveSettings({{}, 0}, {{}, 0}));
    }

    void everythingMovesAndADeadAddonIsSkippedAndNamed() {
        const QString cinemeta = defaultAddonUrls().at(0);
        FakeAccount account;
        account.own = {cinemeta};
        account.refused = {u"https://dead.test/manifest.json"_s};
        FakeDevice device;
        QVERIFY(run<QList<LibraryItem>>([&](auto reply) {
                    static_cast<void>(device.backend->putLibrary(library(1'200), reply));
                }).has_value());
        WatchState state;
        state.videoId = u"tt1"_s;
        state.itemId = u"movie:tt1"_s;
        state.positionSec = 1;
        state.durationSec = 2;
        state.updatedAt = 3;
        QVERIFY(run<QList<WatchState>>([&](auto reply) {
                    static_cast<void>(device.backend->putWatchStates({state}, reply));
                }).has_value());
        QVERIFY(run<SettingsPayload>([&](auto reply) {
                    static_cast<void>(device.backend->putSettings({{u"playbackRate"_s, 1.25}}, 9, reply));
                }).has_value());
        device.setAddons({addon(cinemeta, u"Cinemeta"_s),
                          addon(u"https://dead.test/manifest.json"_s, u"Dead"_s),
                          addon(u"https://alive.test/manifest.json"_s, u"Alive"_s, true)});

        const auto result = run<MoveResult>([&](auto reply) {
            moveRecordsIntoAccount(*device.backend, account.client, [] { return true; }, reply);
        });
        QVERIFY(result.has_value());
        QCOMPARE(result->failedAddons.size(), 1);
        QCOMPARE(result->failedAddons.at(0).transportUrl, u"https://dead.test/manifest.json"_s);
        QCOMPARE(result->failedAddons.at(0).name, u"Dead"_s);
        QCOMPARE(account.calls,
                 (QStringList{u"library:500"_s, u"library:500"_s, u"library:200"_s, u"watch:1"_s,
                              u"settings:9"_s, u"addons:2"_s, u"addons:2"_s,
                              u"patch:id:https://alive.test/manifest.json:true"_s}));
        QCOMPARE(account.own, (QStringList{cinemeta, u"https://alive.test/manifest.json"_s}));
    }

    void anAccountThatCannotBeReachedStopsTheMove() {
        FakeAccount account;
        account.settings = {{u"value"_s, QJsonObject{{u"playbackRate"_s, 2}}}, {u"updatedAt"_s, 4}};
        account.unreachable = {u"https://a.test/manifest.json"_s};
        FakeDevice device;
        QVERIFY(run<SettingsPayload>([&](auto reply) {
                    static_cast<void>(device.backend->putSettings({{u"playbackRate"_s, 1}}, 9, reply));
                }).has_value());
        device.setAddons({addon(u"https://a.test/manifest.json"_s, u"A"_s)});
        const auto result = run<MoveResult>([&](auto reply) {
            moveRecordsIntoAccount(*device.backend, account.client, [] { return true; }, reply);
        });
        QVERIFY(!result.has_value());
        QCOMPARE(result.error().kind, ErrorKind::Network);
        // The account's own settings were kept: it already had some.
        for (const QString& call : account.calls) {
            QVERIFY(!call.startsWith(u"settings:"_s));
        }
    }

    void aMoveStopsWhenTheAccountChanges() {
        FakeAccount account;
        FakeDevice device;
        QVERIFY(run<QList<LibraryItem>>([&](auto reply) {
                    static_cast<void>(device.backend->putLibrary(library(600), reply));
                }).has_value());
        int asked = 0;
        const auto result = run<MoveResult>([&](auto reply) {
            moveRecordsIntoAccount(*device.backend, account.client, [&asked] { return ++asked < 2; },
                                   reply);
        });
        QVERIFY(!result.has_value());
        QCOMPARE(result.error().kind, ErrorKind::Cancelled);
        QCOMPARE(account.calls, QStringList{u"library:500"_s});
    }
};

QTEST_GUILESS_MAIN(AccountMoveTest)
#include "tst_account_move.moc"
