#include "RouteTransport.h"
#include "addons/ProvidedAddons.h"
#include "device/DeviceBackend.h"
#include "device/DeviceStore.h"
#include "vectors.h"

#include <QCryptographicHash>

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTest>

#include <cmath>
#include <limits>

using namespace halo::core;
using namespace halo::core::device;
using halo::testing::RouteTransport;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

class MarkerProtector final : public downloads::DataProtector {
public:
    std::optional<QByteArray> protect(QByteArrayView plain) const override {
        return QByteArray("SEALED:") + plain.toByteArray();
    }
    std::optional<QByteArray> unprotect(QByteArrayView sealed) const override {
        if (!sealed.startsWith("SEALED:")) {
            return std::nullopt;
        }
        return sealed.sliced(7).toByteArray();
    }
};

template <typename T, typename Start>
Result<T> run(Start start) {
    std::optional<Result<T>> result;
    start([&result](Result<T> answer) { result.emplace(std::move(answer)); });
    static_cast<void>(QTest::qWaitFor([&result] { return result.has_value(); }, 5000));
    return std::move(result).value();
}

QJsonObject manifest(const QString& id, const QJsonArray& resources,
                     const QJsonArray& catalogs = {}) {
    return QJsonObject{{u"id"_s, id},
                       {u"version"_s, u"1.0.0"_s},
                       {u"name"_s, id},
                       {u"resources"_s, resources},
                       {u"types"_s, QJsonArray{u"movie"_s, u"series"_s}},
                       {u"catalogs"_s, catalogs},
                       {u"idPrefixes"_s, QJsonArray{u"tt"_s}}};
}

const QString kCatalogAddon = u"https://catalog.test/manifest.json"_s;
const QString kStreamA = u"https://stream-a.test/manifest.json"_s;
const QString kStreamB = u"https://stream-b.test/manifest.json"_s;

QJsonObject streamManifest(const QString& id) {
    return manifest(id, QJsonArray{u"stream"_s, u"subtitles"_s});
}

LibraryItem library(const QString& id, qint64 updatedAt) {
    LibraryItem item;
    item.id = id;
    item.type = u"movie"_s;
    item.name = id;
    item.addedAt = 1;
    item.updatedAt = updatedAt;
    return item;
}

WatchState watch(const QString& videoId, qint64 updatedAt) {
    WatchState state;
    state.videoId = videoId;
    state.itemId = u"movie:"_s + videoId;
    state.positionSec = 10;
    state.durationSec = 100;
    state.updatedAt = updatedAt;
    return state;
}

/// A backend over a temporary folder and scripted add-ons.
struct Fixture {
    explicit Fixture(int timeoutMs = 2000) {
        transport->json(kCatalogAddon,
                        manifest(u"catalog"_s, QJsonArray{u"catalog"_s, u"meta"_s},
                                 QJsonArray{QJsonObject{{u"type"_s, u"movie"_s},
                                                        {u"id"_s, u"top"_s},
                                                        {u"name"_s, u"Top"_s}}}));
        transport->json(kStreamA, streamManifest(u"stream-a"_s));
        transport->json(kStreamB, streamManifest(u"stream-b"_s));
        open();
        backend = std::make_unique<DeviceBackend>(DeviceBackend::Options{
            store.get(), transport, timeoutMs, [this] { return ++clock; },
            [this] { return u"id-%1"_s.arg(++ids); }, {}, {}});
    }

    void open() {
        store = std::make_unique<DeviceStore>(dir.path(), &protector);
        const auto opened = run<std::monostate>([&](auto reply) { store->open(reply); });
        QVERIFY(opened.has_value());
    }

    QList<AddonEntry> install(const QStringList& urls) {
        auto installed = run<QList<AddonEntry>>(
            [&](auto reply) { static_cast<void>(backend->putAddons(urls, reply)); });
        return installed.value_or(QList<AddonEntry>());
    }

    QTemporaryDir dir;
    MarkerProtector protector;
    std::shared_ptr<RouteTransport> transport = std::make_shared<RouteTransport>();
    std::unique_ptr<DeviceStore> store;
    std::unique_ptr<DeviceBackend> backend;
    qint64 clock = 1000;
    int ids = 0;
};

template <typename T>
bool failsWith(const Result<T>& result, int status) {
    return !result.has_value() && result.error().status == status;
}

}  // namespace

class DeviceBackendTest : public QObject {
    Q_OBJECT

private slots:
    // The shared rule in `packages/core/test/vectors/provided-addons.json`.
    void providedAddonsFollowTheSharedVectors() {
        const QJsonObject vectors = halo::testing::loadVectors(u"provided-addons.json"_s);
        const QJsonObject digests = vectors.value(u"digests"_s).toObject();
        for (auto it = digests.begin(); it != digests.end(); ++it) {
            QCOMPARE(addons::transportUrlDigest(it.key()), it.value().toString());
        }
        const QJsonArray cases = vectors.value(u"cases"_s).toArray();
        QVERIFY(!cases.isEmpty());
        for (const QJsonValue& value : cases) {
            const QJsonObject row = value.toObject();
            QList<addons::ProvidingCandidate> candidates;
            for (const QJsonValue& addon : row.value(u"addons"_s).toArray()) {
                const QJsonObject a = addon.toObject();
                candidates.append({a.value(u"id"_s).toString(), a.value(u"transportUrl"_s).toString(),
                                   a.value(u"manifest"_s).toObject(),
                                   a.value(u"turnedOff"_s).toBool(false)});
            }
            QHash<QString, QString> expected;
            const QJsonObject provided = row.value(u"provided"_s).toObject();
            for (auto it = provided.begin(); it != provided.end(); ++it) {
                expected.insert(it.key(), it.value().toString());
            }
            const QString name = row.value(u"name"_s).toString();
            QVERIFY2(addons::providedAddons(candidates) == expected, qPrintable(name));
        }
    }

    void anAddonAnotherProvidesIsMarkedAndNeverAskedUntilTheProviderGoes() {
        Fixture f;
        const QString home = u"http://192.168.1.20:4810/addon/key/manifest.json"_s;
        QJsonObject homeManifest = manifest(u"lms"_s, QJsonArray{u"stream"_s});
        homeManifest.insert(u"name"_s, u"Home server"_s);
        homeManifest.insert(
            u"providedAddons"_s,
            QJsonArray{QJsonObject{
                {u"id"_s, u"stream-b"_s},
                {u"transportUrlSha256"_s,
                 QString::fromLatin1(QCryptographicHash::hash(kStreamB.toUtf8(),
                                                              QCryptographicHash::Sha256)
                                         .toHex())}}});
        f.transport->json(home, homeManifest);
        const QJsonObject none{{u"streams"_s, QJsonArray()}};
        const QString streamA = u"https://stream-a.test/stream/movie/tt1.json"_s;
        const QString streamB = u"https://stream-b.test/stream/movie/tt1.json"_s;
        const QString homeStreams = u"http://192.168.1.20:4810/addon/key/stream/movie/tt1.json"_s;
        f.transport->json(streamA, none);
        f.transport->json(streamB, none);
        f.transport->json(homeStreams, none);
        QCOMPARE(f.install({kStreamA, kStreamB, home}).size(), 3);

        const auto listed =
            run<AddonsResponse>([&](auto reply) { static_cast<void>(f.backend->getAddons(reply)); });
        QVERIFY(listed.has_value());
        QCOMPARE(listed->user.size(), 3);
        QVERIFY(!listed->user.at(0).providedGlobally);
        QVERIFY(listed->user.at(1).providedGlobally);
        QCOMPARE(listed->user.at(1).providedBy, u"Home server"_s);
        QVERIFY(!listed->user.at(2).providedGlobally);

        auto streams = [&f] {
            f.transport->calls.clear();
            const auto answer = run<QJsonObject>([&](auto reply) {
                static_cast<void>(f.backend->getStreams(u"movie"_s, u"tt1"_s, {}, reply));
            });
            QVERIFY(answer.has_value());
        };
        streams();
        QVERIFY(!f.transport->calls.contains(streamB));
        QVERIFY(f.transport->calls.contains(homeStreams));

        // A page holding the list from before may still ask it by id.
        f.transport->json(u"https://stream-b.test/catalog/movie/top.json"_s,
                          {{u"metas"_s, QJsonArray()}});
        const auto catalog = run<QJsonObject>([&](auto reply) {
            static_cast<void>(f.backend->getCatalog(listed->user.at(1).id, u"movie"_s, u"top"_s,
                                                    {}, reply));
        });
        QVERIFY(catalog.has_value());

        // Turned off, the provider provides nothing, and the copy is back.
        const auto saved = run<SettingsPayload>([&](auto reply) {
            static_cast<void>(f.backend->putSettings(
                QJsonObject{{u"disabledAddons"_s, QJsonArray{listed->user.at(2).id}}}, 5, reply));
        });
        QVERIFY(saved.has_value());
        streams();
        QVERIFY(f.transport->calls.contains(streamB));
        QVERIFY(!f.transport->calls.contains(homeStreams));
    }

    void installingFetchesEachManifestOnceInOrder() {
        Fixture f;
        const QList<AddonEntry> installed = f.install({kCatalogAddon, kStreamA});
        QCOMPARE(installed.size(), 2);
        QCOMPARE(installed.at(0).id, u"id-1"_s);
        QCOMPARE(installed.at(0).position, 0);
        QCOMPARE(installed.at(1).transportUrl.value_or(QString()), kStreamA);
        QCOMPARE(installed.at(1).manifest.value(u"id"_s).toString(), u"stream-a"_s);

        const auto listed =
            run<AddonsResponse>([&](auto reply) { static_cast<void>(f.backend->getAddons(reply)); });
        QVERIFY(listed.has_value());
        QVERIFY(listed->global.isEmpty());
        QCOMPARE(listed->user.size(), 2);

        // Kept URLs keep their id and are not fetched again; dropped ones go.
        f.transport->calls.clear();
        const QList<AddonEntry> next = f.install({kStreamB, kCatalogAddon});
        QCOMPARE(next.size(), 2);
        QCOMPARE(next.at(0).id, u"id-3"_s);
        QCOMPARE(next.at(1).id, u"id-1"_s);
        QCOMPARE(next.at(1).position, 1);
        QCOMPARE(f.transport->calls, QStringList{kStreamB});
    }

    void oneBadManifestFailsTheWholeInstall() {
        Fixture f;
        f.transport->json(u"https://broken.test/manifest.json"_s,
                          {{u"id"_s, u""_s}, {u"name"_s, u"x"_s}});
        f.install({kCatalogAddon});
        const auto refused = run<QList<AddonEntry>>([&](auto reply) {
            static_cast<void>(f.backend->putAddons(
                {kCatalogAddon, kStreamA, u"https://broken.test/manifest.json"_s}, reply));
        });
        QVERIFY(failsWith(refused, 400));
        QVERIFY(refused.error().message.contains(u"could not fetch a valid manifest for https://broken.test"_s));
        const auto listed =
            run<AddonsResponse>([&](auto reply) { static_cast<void>(f.backend->getAddons(reply)); });
        QCOMPARE(listed->user.size(), 1);
    }

    void addonListsAreRefusedForBadEntries() {
        Fixture f;
        QStringList fiftyOne;
        for (int i = 0; i < 51; ++i) {
            fiftyOne.append(u"https://a%1.test/manifest.json"_s.arg(i));
        }
        for (const QStringList& urls :
             {QStringList{kStreamA, kStreamA}, QStringList{u"ftp://addon.test/manifest.json"_s},
              QStringList{u"not a url"_s}, fiftyOne}) {
            const auto refused = run<QList<AddonEntry>>(
                [&](auto reply) { static_cast<void>(f.backend->putAddons(urls, reply)); });
            QVERIFY(failsWith(refused, 400));
        }
    }

    void overlappingInstallsBothLand() {
        Fixture f;
        std::optional<Result<QList<AddonEntry>>> first;
        std::optional<Result<QList<AddonEntry>>> second;
        static_cast<void>(f.backend->putAddons(
            {kCatalogAddon}, [&first](Result<QList<AddonEntry>> r) { first.emplace(std::move(r)); }));
        static_cast<void>(f.backend->putAddons({kCatalogAddon, kStreamA},
                                               [&second](Result<QList<AddonEntry>> r) {
                                                   second.emplace(std::move(r));
                                               }));
        QVERIFY(QTest::qWaitFor([&] { return first.has_value() && second.has_value(); }, 5000));
        QVERIFY(first->has_value() && second->has_value());
        // The second started from the first's list: the catalog kept its id.
        QCOMPARE((*second)->at(0).id, (*first)->at(0).id);
    }

    void hidingCatalogsStripsThemButKeepsTheAddonAnswering() {
        Fixture f;
        f.transport->json(u"https://catalog.test/catalog/movie/top.json"_s,
                          {{u"metas"_s, QJsonArray{QJsonObject{{u"id"_s, u"tt1"_s},
                                                              {u"type"_s, u"movie"_s},
                                                              {u"name"_s, u"One"_s}}}}});
        const QString id = f.install({kCatalogAddon}).value(0).id;
        QVERIFY(run<std::monostate>([&](auto reply) {
                    static_cast<void>(f.backend->patchAddon(id, true, reply));
                }).has_value());
        auto listed =
            run<AddonsResponse>([&](auto reply) { static_cast<void>(f.backend->getAddons(reply)); });
        QVERIFY(listed->user.at(0).hideCatalogs);
        QVERIFY(listed->user.at(0).manifest.value(u"catalogs"_s).toArray().isEmpty());
        const auto catalog = run<QJsonObject>([&](auto reply) {
            static_cast<void>(f.backend->getCatalog(id, u"movie"_s, u"top"_s, {}, reply));
        });
        QCOMPARE(catalog->value(u"metas"_s).toArray().at(0).toObject().value(u"id"_s).toString(),
                 u"tt1"_s);

        QVERIFY(run<std::monostate>([&](auto reply) {
                    static_cast<void>(f.backend->patchAddon(id, false, reply));
                }).has_value());
        listed =
            run<AddonsResponse>([&](auto reply) { static_cast<void>(f.backend->getAddons(reply)); });
        QCOMPARE(listed->user.at(0).manifest.value(u"catalogs"_s).toArray().size(), 1);
        QVERIFY(failsWith(run<std::monostate>([&](auto reply) {
                              static_cast<void>(f.backend->patchAddon(u"missing"_s, true, reply));
                          }),
                          404));
    }

    void catalogsAreBoundedAndFailuresMapped() {
        Fixture f;
        f.transport->json(u"https://catalog.test/catalog/movie/top/search=dune.json"_s,
                          {{u"metas"_s, QJsonArray{QJsonObject{{u"id"_s, u"tt2"_s},
                                                              {u"name"_s, u"Dune"_s}}}}});
        f.transport->text(u"https://catalog.test/catalog/movie/top/search=busy.json"_s,
                          "slow down", 429);
        const QString id = f.install({kCatalogAddon}).value(0).id;
        const auto ask = [&](const QString& addonId, const QString& catalogId,
                             const QMap<QString, QString>& extra) {
            return run<QJsonObject>([&](auto reply) {
                static_cast<void>(f.backend->getCatalog(addonId, u"movie"_s, catalogId, extra, reply));
            });
        };
        QCOMPARE(ask(id, u"top"_s, {{u"search"_s, u"dune"_s}})
                     ->value(u"metas"_s).toArray().at(0).toObject().value(u"name"_s).toString(),
                 u"Dune"_s);
        QVERIFY(failsWith(ask(u"nope"_s, u"top"_s, {}), 403));
        QVERIFY(failsWith(ask(id, u"top"_s, {{u"search"_s, QString(257, u'x')}}), 400));
        QMap<QString, QString> tooMany;
        for (int i = 0; i < 9; ++i) {
            tooMany.insert(u"k%1"_s.arg(i), u"v"_s);
        }
        QVERIFY(failsWith(ask(id, u"top"_s, tooMany), 400));
        QVERIFY(failsWith(ask(id, u"missing"_s, {}), 502));
        QVERIFY(failsWith(ask(id, u"top"_s, {{u"search"_s, u"busy"_s}}), 429));
    }

    void metaComesFromTheFirstAddonThatDescribesIt() {
        Fixture f;
        const QString second = u"https://meta-two.test/manifest.json"_s;
        f.transport->json(second, manifest(u"meta-two"_s, QJsonArray{u"meta"_s}));
        f.transport->text(u"https://catalog.test/meta/movie/tt1.json"_s, "boom", 500);
        f.transport->json(u"https://meta-two.test/meta/movie/tt1.json"_s,
                          {{u"meta"_s, QJsonObject{{u"id"_s, u"tt1"_s}, {u"name"_s, u"From two"_s}}}});
        f.install({kStreamA, kCatalogAddon, second});
        const auto meta = run<QJsonObject>([&](auto reply) {
            static_cast<void>(f.backend->getMeta(u"movie"_s, u"tt1"_s, reply));
        });
        QCOMPARE(meta->value(u"meta"_s).toObject().value(u"name"_s).toString(), u"From two"_s);
        QVERIFY(failsWith(run<QJsonObject>([&](auto reply) {
                              static_cast<void>(f.backend->getMeta(u"movie"_s, u"kitsu:1"_s, reply));
                          }),
                          404));
    }

    void streamsAskEveryAddonAndReportFailuresByCode() {
        Fixture f(300);
        const QString hanging = u"https://hanging.test/manifest.json"_s;
        const QString invalid = u"https://invalid.test/manifest.json"_s;
        f.transport->json(hanging, streamManifest(u"hanging"_s));
        f.transport->json(invalid, streamManifest(u"invalid"_s));
        f.transport->json(
            u"https://stream-a.test/stream/movie/tt1.json"_s,
            {{u"streams"_s,
              QJsonArray{QJsonObject{{u"url"_s, u"https://cdn.test/a.mkv"_s},
                                     {u"name"_s, u"A"_s},
                                     {u"behaviorHints"_s, QJsonObject{{u"bingeGroup"_s, u"a"_s}}}},
                         QJsonObject{{u"infoHash"_s, u"abc"_s}},
                         QJsonObject{{u"url"_s, u"magnet:?xt=1"_s}}}}});
        f.transport->text(u"https://stream-b.test/stream/movie/tt1.json"_s, "down", 503);
        f.transport->hang(u"https://hanging.test/stream/movie/tt1.json"_s);
        f.transport->json(u"https://invalid.test/stream/movie/tt1.json"_s, {{u"nope"_s, true}});
        f.install({kStreamA, kStreamB, hanging, invalid, kCatalogAddon});
        const auto result = run<QJsonObject>([&](auto reply) {
            static_cast<void>(f.backend->getStreams(u"movie"_s, u"tt1"_s, {}, reply));
        });
        QVERIFY(result.has_value());
        const QJsonArray results = result->value(u"results"_s).toArray();
        QCOMPARE(results.size(), 1);
        const QJsonObject group = results.at(0).toObject();
        QCOMPARE(group.value(u"addon"_s).toObject(),
                 (QJsonObject{{u"id"_s, u"id-1"_s}, {u"name"_s, u"stream-a"_s}}));
        const QJsonArray streams = group.value(u"streams"_s).toArray();
        QCOMPARE(streams.size(), 1);
        QCOMPARE(streams.at(0).toObject().value(u"url"_s).toString(), u"https://cdn.test/a.mkv"_s);
        QCOMPARE(streams.at(0).toObject().value(u"halo"_s).toObject(),
                 (QJsonObject{{u"rank"_s, 0}, {u"fit"_s, u"fits"_s}}));

        QStringList errors;
        for (const QJsonValue& error : result->value(u"errors"_s).toArray()) {
            const QJsonObject e = error.toObject();
            errors.append(e.value(u"name"_s).toString() + u' ' + e.value(u"code"_s).toString() +
                          u' ' + QString::number(e.value(u"status"_s).toInt()));
        }
        QCOMPARE(errors, (QStringList{u"stream-b upstream_http 503"_s, u"hanging timeout 0"_s,
                                      u"invalid invalid_response 0"_s}));
    }

    void subtitlesValidateTheHashAndReportMatching() {
        Fixture f;
        f.transport->json(
            u"https://stream-a.test/subtitles/movie/tt1/videoHash=0123456789abcdef&videoSize=42.json"_s,
            {{u"subtitles"_s,
              QJsonArray{QJsonObject{{u"id"_s, u"s1"_s},
                                     {u"url"_s, u"https://subs.test/1.srt"_s},
                                     {u"lang"_s, u"eng"_s}},
                         QJsonObject{{u"id"_s, u"s2"_s},
                                     {u"url"_s, u"javascript:alert(1)"_s},
                                     {u"lang"_s, u"eng"_s}}}}});
        f.transport->json(u"https://stream-a.test/subtitles/movie/tt1.json"_s,
                          {{u"subtitles"_s, QJsonArray()}});
        f.install({kStreamA});
        const auto ask = [&](const SubtitleQuery& query) {
            return run<QJsonObject>([&](auto reply) {
                static_cast<void>(f.backend->getSubtitles(u"movie"_s, u"tt1"_s, query, reply));
            });
        };
        QVERIFY(failsWith(ask({u"xyz"_s, std::nullopt, {}}), 400));
        QVERIFY(failsWith(ask({{}, qint64{0}, {}}), 400));

        const auto matched = ask({u"0123456789abcdef"_s, qint64{42}, {}});
        QVERIFY(matched->value(u"hashMatched"_s).toBool());
        const QJsonArray subtitles =
            matched->value(u"results"_s).toArray().at(0).toObject().value(u"subtitles"_s).toArray();
        QCOMPARE(subtitles.size(), 1);
        QCOMPARE(subtitles.at(0).toObject().value(u"id"_s).toString(), u"s1"_s);

        f.transport->calls.clear();
        const auto bare = ask({});
        QVERIFY(!bare->value(u"hashMatched"_s).toBool());
        QCOMPARE(f.transport->calls,
                 QStringList{u"https://stream-a.test/subtitles/movie/tt1.json"_s});
    }

    void nextEpisodeMatchesTheSameAddonAndGroup() {
        Fixture f;
        f.transport->json(
            u"https://catalog.test/meta/series/tt9.json"_s,
            {{u"meta"_s,
              QJsonObject{{u"id"_s, u"tt9"_s},
                          {u"name"_s, u"Show"_s},
                          {u"videos"_s,
                           QJsonArray{QJsonObject{{u"id"_s, u"tt9:1:1"_s}, {u"season"_s, 1}, {u"episode"_s, 1}},
                                      QJsonObject{{u"id"_s, u"tt9:1:2"_s}, {u"season"_s, 1}, {u"episode"_s, 2}}}}}}});
        f.transport->json(
            u"https://stream-a.test/stream/series/tt9%3A1%3A2.json"_s,
            {{u"streams"_s,
              QJsonArray{QJsonObject{{u"url"_s, u"https://cdn.test/other.mkv"_s},
                                     {u"behaviorHints"_s, QJsonObject{{u"bingeGroup"_s, u"other"_s}}}},
                         QJsonObject{{u"url"_s, u"https://cdn.test/two.mkv"_s},
                                     {u"behaviorHints"_s, QJsonObject{{u"bingeGroup"_s, u"grp"_s}}}}}}});
        const QString streamA = f.install({kCatalogAddon, kStreamA}).value(1).id;
        const auto ask = [&](const NextEpisodeQuery& query) {
            return run<QJsonObject>(
                [&](auto reply) { static_cast<void>(f.backend->getNextEpisode(query, reply)); });
        };
        const auto matched = ask({u"series"_s, u"tt9"_s, u"tt9:1:1"_s, streamA, u"grp"_s});
        QCOMPARE(matched->value(u"video"_s).toObject().value(u"id"_s).toString(), u"tt9:1:2"_s);
        QCOMPARE(matched->value(u"stream"_s).toObject().value(u"url"_s).toString(),
                 u"https://cdn.test/two.mkv"_s);

        const auto unmatched = ask({u"series"_s, u"tt9"_s, u"tt9:1:1"_s, streamA, u"none"_s});
        QCOMPARE(unmatched->value(u"video"_s).toObject().value(u"id"_s).toString(), u"tt9:1:2"_s);
        QVERIFY(unmatched->value(u"stream"_s).isNull());

        const auto last = ask({u"series"_s, u"tt9"_s, u"tt9:1:2"_s, {}, {}});
        QVERIFY(last->value(u"video"_s).isNull() && last->value(u"stream"_s).isNull());
        QVERIFY(failsWith(ask({u"series"_s, u"tt404"_s, u"tt404:1:1"_s, {}, {}}), 404));
    }

    void streamsAreRankedForTheDevice() {
        Fixture f;
        f.transport->json(
            u"https://stream-a.test/stream/movie/tt1.json"_s,
            {{u"streams"_s,
              QJsonArray{QJsonObject{{u"url"_s, u"https://cdn.test/remux.mkv"_s},
                                     {u"title"_s, u"Film.2160p.Remux 60 GB"_s}},
                         QJsonObject{{u"url"_s, u"https://cdn.test/web.mkv"_s},
                                     {u"title"_s, u"Film.1080p.WEB 5 GB"_s}}}}});
        f.install({kStreamA});
        const auto ranked = run<QJsonObject>([&](auto reply) {
            static_cast<void>(f.backend->getStreams(u"movie"_s, u"tt1"_s, {20.0, 7200}, reply));
        });
        const QJsonArray streams =
            ranked->value(u"results"_s).toArray().at(0).toObject().value(u"streams"_s).toArray();
        QCOMPARE(streams.at(0).toObject().value(u"halo"_s).toObject(),
                 (QJsonObject{{u"rank"_s, 1}, {u"fit"_s, u"overBudget"_s}}));
        QCOMPARE(streams.at(1).toObject().value(u"halo"_s).toObject(),
                 (QJsonObject{{u"rank"_s, 0}, {u"fit"_s, u"fits"_s}}));
    }

    void aCancelledRequestAnswersCancelled() {
        Fixture f;
        f.transport->hang(u"https://stream-a.test/stream/movie/tt1.json"_s);
        f.install({kStreamA});
        std::optional<Result<QJsonObject>> result;
        const Call call = f.backend->getStreams(
            u"movie"_s, u"tt1"_s, {}, [&result](Result<QJsonObject> r) { result.emplace(std::move(r)); });
        QTest::qWait(20);
        call->cancel();
        QVERIFY(QTest::qWaitFor([&result] { return result.has_value(); }, 1000));
        QCOMPARE(result->error().kind, ErrorKind::Cancelled);
    }

    void libraryIsNewestWinsWithFixedTypeAndTombstones() {
        Fixture f;
        const auto put = [&](const LibraryItem& item) {
            return run<QList<LibraryItem>>(
                [&](auto reply) { static_cast<void>(f.backend->putLibrary({item}, reply)); })
                .value();
        };
        LibraryItem original = library(u"movie:tt1"_s, 10);
        original.name = u"Original"_s;
        put(original);
        LibraryItem tie = library(u"movie:tt1"_s, 10);
        tie.name = u"Tie"_s;
        QCOMPARE(put(tie).at(0).name, u"Original"_s);
        LibraryItem renamed = library(u"movie:tt1"_s, 11);
        renamed.name = u"Renamed"_s;
        renamed.type = u"series"_s;
        QList<LibraryItem> rows = put(renamed);
        QCOMPARE(rows.at(0).name, u"Renamed"_s);
        QCOMPARE(rows.at(0).type, u"movie"_s);
        LibraryItem removed = library(u"movie:tt1"_s, 20);
        removed.removedAt = 20;
        put(removed);
        rows = put(library(u"movie:tt1"_s, 15));
        QCOMPARE(rows.at(0).removedAt.value_or(0), 20);
        const auto all = run<QList<LibraryItem>>(
            [&](auto reply) { static_cast<void>(f.backend->getLibrary(reply)); });
        QCOMPARE(all->size(), 1);
        QCOMPARE(all->at(0).removedAt.value_or(0), 20);
    }

    void rowsTheServerWouldRefuseAreRefusedWhole() {
        Fixture f;
        const auto putLibrary = [&](const QList<LibraryItem>& items) {
            return run<QList<LibraryItem>>(
                [&](auto reply) { static_cast<void>(f.backend->putLibrary(items, reply)); });
        };
        const auto putWatch = [&](const WatchState& state) {
            return run<QList<WatchState>>(
                [&](auto reply) { static_cast<void>(f.backend->putWatchStates({state}, reply)); });
        };
        QVERIFY(failsWith(putLibrary({library(u"movie:tt1"_s, 1), library(u""_s, 1)}), 400));
        LibraryItem badPoster = library(u"movie:tt1"_s, 1);
        badPoster.poster = u"not a url"_s;
        QVERIFY(failsWith(putLibrary({badPoster}), 400));
        WatchState negative = watch(u"tt1"_s, 1);
        negative.positionSec = -1;
        QVERIFY(failsWith(putWatch(negative), 400));
        WatchState infinite = watch(u"tt1"_s, 1);
        infinite.positionSec = std::numeric_limits<double>::infinity();
        QVERIFY(failsWith(putWatch(infinite), 400));
        WatchState longName = watch(u"tt1"_s, 1);
        longName.name = QString(513, u'x');
        QVERIFY(failsWith(putWatch(longName), 400));
        f.store->flush();
        QVERIFY(QDir(f.dir.path()).entryList(QDir::Files).isEmpty());
    }

    void overlappingProgressReportsBothLand() {
        Fixture f;
        int answered = 0;
        static_cast<void>(f.backend->putWatchStates({watch(u"tt1"_s, 5)},
                                                    [&answered](auto) { ++answered; }));
        static_cast<void>(f.backend->putWatchStates({watch(u"tt2"_s, 6)},
                                                    [&answered](auto) { ++answered; }));
        QVERIFY(QTest::qWaitFor([&answered] { return answered == 2; }, 2000));
        const auto rows = run<QList<WatchState>>(
            [&](auto reply) { static_cast<void>(f.backend->getWatchStates(reply)); });
        QCOMPARE(rows->size(), 2);
    }

    void aRemovalIsKeptButNeverReturned() {
        Fixture f;
        const auto put = [&](const QList<WatchState>& states) {
            return run<QList<WatchState>>(
                       [&](auto reply) { static_cast<void>(f.backend->putWatchStates(states, reply)); })
                .value();
        };
        WatchState named = watch(u"tt1"_s, 10);
        named.name = u"Gone"_s;
        put({named, watch(u"tt2"_s, 10)});
        WatchState removal = watch(u"tt1"_s, 20);
        removal.positionSec = 0;
        removal.durationSec = 0;
        removal.removedAt = 20;
        QCOMPARE(put({removal}).size(), 1);
        QCOMPARE(put({watch(u"tt1"_s, 15)}).size(), 1);
        const Result<QList<WatchState>> stored = f.backend->storedWatchStates();
        QVERIFY(stored.has_value());
        bool kept = false;
        for (const WatchState& state : *stored) {
            kept = kept || (state.videoId == u"tt1"_s && state.removedAt == 20);
        }
        QVERIFY(kept);
        WatchState replay = watch(u"tt1"_s, 30);
        replay.positionSec = 12;
        const QList<WatchState> rows = put({replay});
        QCOMPARE(rows.size(), 2);
    }

    void settingsAreNewestWinsAndValidated() {
        Fixture f;
        const auto put = [&](const QJsonObject& value, qint64 updatedAt) {
            return run<SettingsPayload>([&](auto reply) {
                static_cast<void>(f.backend->putSettings(value, updatedAt, reply));
            });
        };
        const auto empty =
            run<SettingsPayload>([&](auto reply) { static_cast<void>(f.backend->getSettings(reply)); });
        QCOMPARE(empty->updatedAt, 0);
        const QJsonObject value{{u"preferredSubtitleLang"_s, u"eng"_s},
                                {u"futureSetting"_s, QJsonObject{{u"nested"_s, true}}}};
        QCOMPARE(put(value, 10)->value, value);
        const auto older = put({{u"preferredSubtitleLang"_s, u"fre"_s}}, 9);
        QCOMPARE(older->value, value);
        QCOMPARE(older->updatedAt, 10);
        QVERIFY(failsWith(put({{u"playbackRate"_s, 9}}, 11), 400));
        QVERIFY(failsWith(put({{u"videoFitMode"_s, u"stretch"_s}}, 11), 400));
        QVERIFY(failsWith(put({}, 0), 400));
    }

    void everythingSurvivesAReopen() {
        Fixture f;
        f.install({kStreamA});
        static_cast<void>(run<QList<LibraryItem>>([&](auto reply) {
            static_cast<void>(f.backend->putLibrary({library(u"movie:tt1"_s, 5)}, reply));
        }));
        f.backend.reset();
        f.store.reset();
        // The URLs are sealed on disk; the manifests are not.
        QFile file(f.dir.filePath(u"addons.json"_s));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray onDisk = file.readAll();
        QVERIFY(!onDisk.contains("https://stream-a.test"));
        QVERIFY(onDisk.contains("stream-a"));
        file.close();

        f.open();
        f.backend = std::make_unique<DeviceBackend>(
            DeviceBackend::Options{f.store.get(), f.transport, 2000, {}, {}, {}, {}});
        const auto listed =
            run<AddonsResponse>([&](auto reply) { static_cast<void>(f.backend->getAddons(reply)); });
        QCOMPARE(listed->user.at(0).transportUrl.value_or(QString()), kStreamA);
        const auto items =
            run<QList<LibraryItem>>([&](auto reply) { static_cast<void>(f.backend->getLibrary(reply)); });
        QCOMPARE(items->size(), 1);
    }

    void anUnreadableDocumentIsReportedNotReplaced() {
        QTemporaryDir dir;
        {
            QFile file(dir.filePath(u"library.json"_s));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("{ not json");
        }
        {
            QFile file(dir.filePath(u"watch-states.json"_s));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(R"({"version":2,"states":[]})");
        }
        MarkerProtector protector;
        DeviceStore store(dir.path(), &protector);
        QVERIFY(run<std::monostate>([&](auto reply) { store.open(reply); }).has_value());
        DeviceBackend backend({&store, std::make_shared<RouteTransport>(), 2000, {}, {}, {}, {}});
        const auto read = run<QList<LibraryItem>>(
            [&](auto reply) { static_cast<void>(backend.getLibrary(reply)); });
        QCOMPARE(read.error().kind, ErrorKind::Storage);
        const auto write = run<QList<LibraryItem>>([&](auto reply) {
            static_cast<void>(backend.putLibrary({library(u"movie:tt1"_s, 1)}, reply));
        });
        QCOMPARE(write.error().kind, ErrorKind::Storage);
        store.flush();
        QFile file(dir.filePath(u"library.json"_s));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("{ not json"));
        const auto watched = run<QList<WatchState>>(
            [&](auto reply) { static_cast<void>(backend.getWatchStates(reply)); });
        QCOMPARE(watched.error().kind, ErrorKind::Storage);
    }

    void magnetsAreNeverOfferedOnADevice() {
        Fixture f;
        const auto capabilities = run<QJsonObject>(
            [&](auto reply) { static_cast<void>(f.backend->getCapabilities(reply)); });
        QCOMPARE(capabilities->value(u"magnets"_s).toBool(true), false);
    }
};

QTEST_GUILESS_MAIN(DeviceBackendTest)
#include "tst_device_backend.moc"
