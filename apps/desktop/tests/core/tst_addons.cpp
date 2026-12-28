#include "RouteTransport.h"
#include "addons/AddonList.h"
#include "addons/AddonNormalize.h"
#include "addons/AddonProtocol.h"
#include "addons/AddonResolver.h"
#include "addons/AddonSummary.h"

#include <QElapsedTimer>
#include <QJsonArray>
#include <QTest>

using namespace halo::core;
using namespace halo::core::addons;
using halo::testing::RouteTransport;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

template <typename T, typename Start>
Result<T> run(Start start) {
    std::optional<Result<T>> result;
    start([&result](Result<T> answer) { result.emplace(std::move(answer)); });
    static_cast<void>(QTest::qWaitFor([&result] { return result.has_value(); }, 5000));
    return std::move(result).value();
}

QJsonObject manifest(const QString& id, const QString& name, const QJsonArray& resources,
                     const QJsonArray& idPrefixes) {
    return QJsonObject{{u"id"_s, id},
                       {u"version"_s, u"1.0.0"_s},
                       {u"name"_s, name},
                       {u"resources"_s, resources},
                       {u"types"_s, QJsonArray{u"movie"_s, u"series"_s}},
                       {u"idPrefixes"_s, idPrefixes},
                       {u"catalogs"_s, QJsonArray()}};
}

const ResolvableAddon kCinemeta{
    u"a1"_s, u"https://cinemeta.test/manifest.json"_s,
    manifest(u"com.linvo.cinemeta"_s, u"Cinemeta"_s, QJsonArray{u"catalog"_s, u"meta"_s},
             QJsonArray{u"tt"_s})};
const ResolvableAddon kTmdb{
    u"a2"_s, u"https://tmdb.test/manifest.json"_s,
    manifest(u"tmdb-addon"_s, u"The Movie Database Addon"_s, QJsonArray{u"catalog"_s, u"meta"_s},
             QJsonArray{u"tmdb:"_s})};

QJsonArray pictured() {
    return QJsonArray{
        QJsonObject{{u"name"_s, u"Ahaan Panday"_s},
                    {u"character"_s, u"Krish Kapoor"_s},
                    {u"photo"_s, u"https://image.tmdb.org/a.jpg"_s}},
        QJsonObject{{u"name"_s, u"Aneet Padda"_s},
                    {u"character"_s, u"Vaani Batra"_s},
                    {u"photo"_s, u"https://image.tmdb.org/b.jpg"_s}},
    };
}

struct Fixture {
    std::shared_ptr<RouteTransport> transport = std::make_shared<RouteTransport>();
    AddonResolver resolver{{transport, 2000, [] { return qint64{1'700'000'000'000}; }}};
};

}  // namespace

class AddonsTest : public QObject {
    Q_OBJECT

private slots:
    // Cinemeta sends every catalog on to a host of its own.
    void anAnswerOnAnotherHostIsRead() {
        Fixture fixture;
        fixture.transport->redirect(u"https://cinemeta.test/catalog/movie/top.json"_s,
                                    u"https://catalogs.test/top/catalog/movie/top.json"_s);
        fixture.transport->json(u"https://catalogs.test/top/catalog/movie/top.json"_s,
                                {{u"metas"_s, QJsonArray{QJsonObject{{u"id"_s, u"tt1"_s},
                                                                     {u"type"_s, u"movie"_s},
                                                                     {u"name"_s, u"Film"_s}}}}});
        const auto catalog = run<QJsonObject>([&](auto reply) {
            static_cast<void>(
                fixture.resolver.fetchCatalog(kCinemeta, u"movie"_s, u"top"_s, {}, reply));
        });
        QVERIFY(catalog.has_value());
        QCOMPARE(catalog->value(u"metas"_s).toArray().size(), 1);
    }

    void cutOffDescriptionsEndAtAWholeWord() {
        const QString whole = u"word "_s.repeated(45);
        const QString cutOff = whole + u"terri..."_s;
        const QString ended = whole.trimmed() + u"\u2026"_s;
        const QJsonObject film{
            {u"id"_s, u"tt1"_s}, {u"name"_s, u"Film"_s}, {u"description"_s, cutOff}};
        Fixture f;
        f.transport->json(u"https://cinemeta.test/catalog/movie/top.json"_s,
                          {{u"metas"_s, QJsonArray{film}}});
        f.transport->json(u"https://cinemeta.test/meta/movie/tt1.json"_s, {{u"meta"_s, film}});

        const auto catalog = run<QJsonObject>([&](auto reply) {
            static_cast<void>(
                f.resolver.fetchCatalog(kCinemeta, u"movie"_s, u"top"_s, {}, reply));
        });
        QVERIFY(catalog.has_value());
        const QJsonObject listed = catalog->value(u"metas"_s).toArray().first().toObject();
        QCOMPARE(listed.value(u"description"_s).toString(), ended);

        const auto title = run<std::optional<QJsonObject>>([&](auto reply) {
            static_cast<void>(
                f.resolver.resolveMetaWithCast({kCinemeta}, u"movie"_s, u"tt1"_s, reply));
        });
        QVERIFY(title.has_value() && title->has_value());
        const QJsonObject shown = (*title)->value(u"meta"_s).toObject();
        QCOMPARE(shown.value(u"description"_s).toString(), ended);
    }

    // Shaped as real add-ons send them: Cinemeta's catalogs once per type,
    // plus two that need an extra and are no rows; a stream add-on with a
    // type of its own; an add-on with no resources at all.
    void anAddonIsSummarizedFromWhatItDeclares() {
        const auto catalog = [](const QString& type, const QString& name, bool needsExtra) {
            QJsonObject entry{{u"type"_s, type}, {u"id"_s, name.toLower()}, {u"name"_s, name}};
            if (needsExtra)
                entry.insert(u"extraRequired"_s, QJsonArray{u"lastVideoIds"_s});
            return entry;
        };
        const QJsonObject cinemeta{
            {u"resources"_s, QJsonArray{u"catalog"_s, QJsonObject{{u"name"_s, u"meta"_s}},
                                       u"addon_catalog"_s}},
            {u"types"_s, QJsonArray{u"movie"_s, u"series"_s}},
            {u"catalogs"_s, QJsonArray{catalog(u"movie"_s, u"Popular"_s, false),
                                       catalog(u"series"_s, u"Popular"_s, false),
                                       catalog(u"movie"_s, u"New"_s, false),
                                       catalog(u"series"_s, u"Last videos"_s, true)}}};
        const AddonSummary meta = summarizeAddon(cinemeta);
        QCOMPARE(meta.kinds, (QStringList{u"catalog"_s, u"meta"_s}));
        QCOMPARE(meta.forLine, u"Movies and series"_s);
        QCOMPARE(meta.catalogNames, (QStringList{u"Popular"_s, u"New"_s}));
        QCOMPARE(meta.catalogCount, 3);

        const AddonSummary streams = summarizeAddon(QJsonObject{
            {u"resources"_s, QJsonArray{u"stream"_s}},
            {u"types"_s, QJsonArray{u"movie"_s, u"series"_s, u"anime"_s, u"other"_s}},
            {u"catalogs"_s, QJsonArray{}}});
        QCOMPARE(streams.kinds, QStringList{u"stream"_s});
        QCOMPARE(streams.forLine, u"Movies, series, anime and more"_s);
        QCOMPARE(streams.catalogCount, 0);

        const AddonSummary empty = summarizeAddon(QJsonObject{{u"resources"_s, QJsonArray{}}});
        QVERIFY(empty.kinds.isEmpty());
        QVERIFY(empty.forLine.isEmpty());
    }

    void urlsFollowTheProtocol() {
        QCOMPARE(transportBase(u"https://a.test/x/manifest.json"_s), u"https://a.test/x"_s);
        QCOMPARE(transportBase(u"https://a.test/x/"_s), u"https://a.test/x"_s);
        QCOMPARE(resourceUrl(u"https://a.test/manifest.json"_s, u"meta"_s, u"movie"_s, u"tmdb:5"_s)
                     .toString(QUrl::FullyEncoded),
                 u"https://a.test/meta/movie/tmdb%3A5.json"_s);
        QCOMPARE(resourceUrl(u"https://a.test"_s, u"catalog"_s, u"movie"_s, u"top"_s,
                             {{u"search"_s, u"the thing"_s}, {u"skip"_s, u"100"_s}})
                     .toString(QUrl::FullyEncoded),
                 u"https://a.test/catalog/movie/top/search=the%20thing&skip=100.json"_s);
    }

    void aConfigurableAddonNamesItsSettingsPage() {
        const QJsonObject configurable{
            {u"behaviorHints"_s, QJsonObject{{u"configurable"_s, true}}}};
        // A configured address keeps its exact spelling, keys and `|` included.
        QCOMPARE(configureUrl(u"https://a.test/providers=x|y,debrid=KEY/manifest.json"_s, configurable),
                 u"https://a.test/providers=x|y,debrid=KEY/configure"_s);
        QCOMPARE(configureUrl(u"http://a.test/manifest.json"_s, configurable),
                 u"http://a.test/configure"_s);
        // Says nothing, or says no.
        QVERIFY(configureUrl(u"https://a.test/manifest.json"_s, {}).isEmpty());
        QVERIFY(configureUrl(u"https://a.test/manifest.json"_s,
                             {{u"behaviorHints"_s, QJsonObject{{u"configurable"_s, false}}}})
                    .isEmpty());
        QVERIFY(configureUrl(u"https://a.test/manifest.json"_s,
                             {{u"behaviorHints"_s, QJsonObject{{u"configurable"_s, u"yes"_s}}}})
                    .isEmpty());
        // Not an http(s) manifest address.
        QVERIFY(configureUrl(u"https://a.test/addon"_s, configurable).isEmpty());
        QVERIFY(configureUrl(u"file:///c:/manifest.json"_s, configurable).isEmpty());
        QVERIFY(configureUrl(u"javascript:alert(1)//manifest.json"_s, configurable).isEmpty());
        QVERIFY(configureUrl(QString(), configurable).isEmpty());
    }

    void anInstallLinkIsReadAsItsAddress() {
        QCOMPARE(addonLinkFromPaste(u"  stremio://a.test/x|y/manifest.json \n"_s),
                 u"https://a.test/x|y/manifest.json"_s);
        QCOMPARE(addonLinkFromPaste(u"STREMIO://a.test/manifest.json"_s),
                 u"https://a.test/manifest.json"_s);
        QCOMPARE(addonLinkFromPaste(u" https://a.test/manifest.json"_s),
                 u"https://a.test/manifest.json"_s);
        QCOMPARE(addonLinkFromPaste(u"http://a.test/manifest.json"_s),
                 u"http://a.test/manifest.json"_s);
        QVERIFY(!isHttpUrl(addonLinkFromPaste(u"stremio:///discover/x"_s)));
    }

    void aChangedAddonKeepsItsPlace() {
        const QString cinemeta = u"https://cinemeta.test/manifest.json"_s;
        const QString old = u"https://t.test/providers=a|b,key=OLD/manifest.json"_s;
        const QString other = u"https://other.test/manifest.json"_s;
        const QStringList own{cinemeta, old, other};
        const QStringList builtIn{cinemeta};
        const QStringList global{u"https://shared.test/manifest.json"_s};

        // In its own place, from a pasted install link.
        const auto changed = replaceAddon(own, global, builtIn, old,
                                          u" stremio://t.test/providers=a|b,key=NEW/manifest.json "_s);
        QVERIFY(changed.has_value());
        QCOMPARE(*changed, (QStringList{cinemeta, u"https://t.test/providers=a|b,key=NEW/manifest.json"_s,
                                        other}));
        // The same address: nothing to change.
        const auto same = replaceAddon(own, global, builtIn, old, old);
        QVERIFY(same.has_value());
        QCOMPARE(*same, own);

        const auto refused = [&](const QString& from, const QString& pasted) {
            const auto answer = replaceAddon(own, global, builtIn, from, pasted);
            return answer.has_value() ? std::optional<ReplaceRefusal>() : std::optional(answer.error());
        };
        QCOMPARE(refused(old, u"not a link"_s), std::optional(ReplaceRefusal::NotALink));
        QCOMPARE(refused(old, u"file:///c:/manifest.json"_s), std::optional(ReplaceRefusal::NotALink));
        QCOMPARE(refused(old, QString()), std::optional(ReplaceRefusal::NotALink));
        QCOMPARE(refused(cinemeta, u"https://new.test/manifest.json"_s),
                 std::optional(ReplaceRefusal::BuiltIn));
        QCOMPARE(refused(u"https://gone.test/manifest.json"_s, u"https://new.test/manifest.json"_s),
                 std::optional(ReplaceRefusal::NotInList));
        QCOMPARE(refused(old, other), std::optional(ReplaceRefusal::AlreadyInstalled));
        QCOMPARE(refused(old, u"https://shared.test/manifest.json"_s),
                 std::optional(ReplaceRefusal::AlreadyForEveryone));
    }

    void resourcesFollowTypesAndPrefixes() {
        const QJsonObject mixed{
            {u"resources"_s,
             QJsonArray{u"catalog"_s,
                        QJsonObject{{u"name"_s, u"stream"_s},
                                    {u"types"_s, QJsonArray{u"series"_s}},
                                    {u"idPrefixes"_s, QJsonArray{u"kitsu:"_s}}}}},
            {u"types"_s, QJsonArray{u"movie"_s}},
            {u"idPrefixes"_s, QJsonArray{u"tt"_s}},
        };
        QVERIFY(supportsResource(mixed, u"catalog"_s, u"movie"_s));
        QVERIFY(supportsResource(mixed, u"catalog"_s, u"movie"_s, u"tt1"_s));
        QVERIFY(!supportsResource(mixed, u"catalog"_s, u"movie"_s, u"kitsu:1"_s));
        QVERIFY(!supportsResource(mixed, u"catalog"_s, u"series"_s));
        QVERIFY(supportsResource(mixed, u"stream"_s, u"series"_s, u"kitsu:1"_s));
        QVERIFY(!supportsResource(mixed, u"stream"_s, u"series"_s, u"tt1"_s));
        QVERIFY(!supportsResource(mixed, u"stream"_s, u"movie"_s, u"kitsu:1"_s));
    }

    void manifestsAreCheckedLoosely() {
        const QJsonObject good = kCinemeta.manifest;
        QVERIFY(isValidManifest(good));
        QJsonObject extra = good;
        extra.insert(u"behaviorHints"_s, QJsonObject{{u"configurable"_s, true}});
        QVERIFY(isValidManifest(extra));
        for (const QString& key : {u"id"_s, u"name"_s, u"version"_s, u"types"_s, u"resources"_s,
                                   u"catalogs"_s}) {
            QJsonObject missing = good;
            missing.remove(key);
            QVERIFY2(!isValidManifest(missing), qPrintable(key));
        }
        QJsonObject badCatalog = good;
        badCatalog.insert(u"catalogs"_s, QJsonArray{QJsonObject{{u"type"_s, u"movie"_s}}});
        QVERIFY(!isValidManifest(badCatalog));
    }

    void addonNamesCannotCarryLinksOrKeys() {
        QCOMPARE(safeAddonName(u"  AcmeStreams\n  RD "_s), u"AcmeStreams RD"_s);
        QCOMPARE(safeAddonName(u"see https://x.test"_s), u"Addon"_s);
        QCOMPARE(safeAddonName(u"a/b"_s), u"Addon"_s);
        QCOMPARE(safeAddonName(u"key 0123456789abcdef0123456789abcdef"_s), u"Addon"_s);
        QCOMPARE(safeAddonName(QJsonValue(5)), u"Addon"_s);
        QCOMPARE(safeAddonName(u"   "_s), u"Addon"_s);
        QCOMPARE(safeAddonName(u"abc "_s.repeated(25)).size(), 80);
    }

    void namesOnlyMetaGainsTheTmdbCast() {
        Fixture f;
        f.transport->json(
            u"https://cinemeta.test/meta/movie/tt28037987.json"_s,
            {{u"meta"_s, QJsonObject{{u"id"_s, u"tt28037987"_s},
                                     {u"type"_s, u"movie"_s},
                                     {u"name"_s, u"Saiyaara"_s},
                                     {u"cast"_s, QJsonArray{u"Ahaan Panday"_s}},
                                     {u"awards"_s, u"40 wins"_s}}}});
        f.transport->json(u"https://tmdb.test/meta/movie/tt28037987.json"_s,
                          {{u"meta"_s, QJsonObject{{u"id"_s, u"tmdb:1"_s},
                                                   {u"app_extras"_s,
                                                    QJsonObject{{u"cast"_s, pictured()}}}}}});
        const auto answer = run<std::optional<QJsonObject>>([&](auto reply) {
            static_cast<void>(f.resolver.resolveMetaWithCast({kCinemeta, kTmdb}, u"movie"_s,
                                                              u"tt28037987"_s, reply));
        });
        QVERIFY(answer.has_value() && answer->has_value());
        const QJsonObject meta = (*answer)->value(u"meta"_s).toObject();
        QCOMPARE(meta.value(u"id"_s).toString(), u"tt28037987"_s);
        QCOMPARE(meta.value(u"awards"_s).toString(), u"40 wins"_s);
        QCOMPARE(meta.value(u"app_extras"_s).toObject().value(u"cast"_s).toArray(), pictured());
    }

    void aFailingOrMissingTmdbAddonLeavesTheMeta() {
        Fixture f;
        const QJsonObject meta{{u"id"_s, u"tt1"_s},
                               {u"type"_s, u"movie"_s},
                               {u"name"_s, u"X"_s},
                               {u"cast"_s, QJsonArray{u"A"_s}}};
        f.transport->json(u"https://cinemeta.test/meta/movie/tt1.json"_s, {{u"meta"_s, meta}});
        for (const QList<ResolvableAddon>& addons :
             {QList<ResolvableAddon>{kCinemeta, kTmdb}, QList<ResolvableAddon>{kCinemeta}}) {
            const auto answer = run<std::optional<QJsonObject>>([&](auto reply) {
                static_cast<void>(
                    f.resolver.resolveMetaWithCast(addons, u"movie"_s, u"tt1"_s, reply));
            });
            QVERIFY(answer.has_value() && answer->has_value());
            QCOMPARE((*answer)->value(u"meta"_s).toObject(), meta);
        }
    }

    void onlyImdbIdsAreSentForACast() {
        Fixture f;
        f.transport->json(u"https://tmdb.test/meta/movie/tmdb%3A5.json"_s,
                          {{u"meta"_s, QJsonObject{{u"id"_s, u"tmdb:5"_s}, {u"name"_s, u"Y"_s}}}});
        const auto answer = run<std::optional<QJsonObject>>([&](auto reply) {
            static_cast<void>(
                f.resolver.resolveMetaWithCast({kCinemeta, kTmdb}, u"movie"_s, u"tmdb:5"_s, reply));
        });
        QVERIFY(answer.has_value() && answer->has_value());
        QCOMPARE(f.transport->callsTo(u"https://tmdb.test/"_s), 1);
    }

    void castIsBoundedAndKeepsHttpsPhotosOnly() {
        const auto cast = sanitizeCast(QJsonArray{
            QJsonObject{{u"name"_s, u"  Ahaan Panday "_s},
                        {u"character"_s, u"Krish"_s},
                        {u"photo"_s, u"https://img.test/a.jpg"_s}},
            QJsonObject{{u"name"_s, u"No Photo"_s}, {u"photo"_s, u"http://img.test/plain.jpg"_s}},
            QJsonObject{{u"name"_s, u""_s}, {u"photo"_s, u"https://img.test/c.jpg"_s}},
            QJsonObject{{u"name"_s, QString(201, u'x')}},
            u"not a person"_s,
        });
        QVERIFY(cast.has_value());
        QCOMPARE(*cast, (QJsonArray{QJsonObject{{u"name"_s, u"Ahaan Panday"_s},
                                                {u"character"_s, u"Krish"_s},
                                                {u"photo"_s, u"https://img.test/a.jpg"_s}},
                                    QJsonObject{{u"name"_s, u"No Photo"_s}}}));
        QVERIFY(!sanitizeCast(QJsonArray{QJsonObject{{u"name"_s, u"Nobody pictured"_s}}}));
        QVERIFY(!sanitizeCast(u"nope"_s));
    }

    void aCastMemberCarriesAValidTmdbId() {
        const auto cast = sanitizeCast(QJsonArray{
            QJsonObject{{u"name"_s, u"Server Id"_s},
                        {u"tmdbId"_s, 11},
                        {u"photo"_s, u"https://image.tmdb.org/t/p/w185/a.jpg"_s}},
            QJsonObject{{u"name"_s, u"Addon Id"_s}, {u"id"_s, 12}},
            QJsonObject{{u"name"_s, u"Bad Id"_s}, {u"id"_s, u"13"_s}},
            QJsonObject{{u"name"_s, u"Fraction"_s}, {u"tmdbId"_s, 1.25}, {u"id"_s, 0}},
            QJsonObject{{u"name"_s, u"Both"_s}, {u"tmdbId"_s, 14}, {u"id"_s, 15}},
        });
        QVERIFY(cast.has_value());
        QList<QJsonValue> ids;
        for (const QJsonValue& person : *cast) {
            ids.append(person.toObject().value(u"tmdbId"_s));
        }
        QCOMPARE(ids, (QList<QJsonValue>{11, 12, QJsonValue::Undefined, QJsonValue::Undefined, 14}));
    }

    void anAnswerWithoutAMetaIsAMiss() {
        const ResolvableAddon second{u"a3"_s, u"https://second.test/manifest.json"_s,
                                     kCinemeta.manifest};
        for (const QJsonObject& empty :
             {QJsonObject{{u"meta"_s, QJsonValue::Null}}, QJsonObject{{u"meta"_s, QJsonObject()}},
              QJsonObject()}) {
            Fixture f;
            f.transport->json(u"https://cinemeta.test/meta/series/tt1.json"_s, empty);
            f.transport->json(u"https://second.test/meta/series/tt1.json"_s,
                              {{u"meta"_s, QJsonObject{{u"id"_s, u"tt1"_s}, {u"name"_s, u"Real"_s}}}});
            const auto answer = run<std::optional<QJsonObject>>([&](auto reply) {
                static_cast<void>(f.resolver.resolveMetaWithCast({kCinemeta, second}, u"series"_s,
                                                                  u"tt1"_s, reply));
            });
            QVERIFY(answer.has_value() && answer->has_value());
            QCOMPARE((*answer)->value(u"meta"_s).toObject().value(u"name"_s).toString(),
                     u"Real"_s);
            QCOMPARE(f.transport->calls.size(), 2);
        }
    }

    void noAddonNamingTheTitleIsNothing() {
        Fixture f;
        f.transport->json(u"https://cinemeta.test/meta/series/tt1.json"_s,
                          {{u"meta"_s, QJsonValue::Null}});
        const auto answer = run<std::optional<QJsonObject>>([&](auto reply) {
            static_cast<void>(
                f.resolver.resolveMetaWithCast({kCinemeta}, u"series"_s, u"tt1"_s, reply));
        });
        QVERIFY(answer.has_value());
        QVERIFY(!answer->has_value());
    }

    void aStalledAddonIsReportedAsATimeout() {
        Fixture f;
        const ResolvableAddon streams{
            u"s1"_s, u"https://slow.test/manifest.json"_s,
            manifest(u"slow"_s, u"Slow"_s, QJsonArray{u"stream"_s}, QJsonArray{u"tt"_s})};
        f.transport->hang(u"https://slow.test/stream/movie/tt1.json"_s);
        QElapsedTimer timer;
        timer.start();
        const auto answer = run<QJsonObject>([&](auto reply) {
            static_cast<void>(f.resolver.resolveStreams({streams}, u"movie"_s, u"tt1"_s, reply));
        });
        QVERIFY(answer.has_value());
        QVERIFY(timer.elapsed() >= 1900);
        const QJsonArray errors = answer->value(u"errors"_s).toArray();
        QCOMPARE(errors.size(), 1);
        QCOMPARE(errors.at(0).toObject().value(u"code"_s).toString(), u"timeout"_s);
        QCOMPARE(errors.at(0).toObject().value(u"name"_s).toString(), u"Slow"_s);
    }

    void aCancelledResolutionAnswersCancelled() {
        Fixture f;
        f.transport->hang(u"https://cinemeta.test/meta/movie/tt1.json"_s);
        std::optional<Result<std::optional<QJsonObject>>> result;
        const Call call = f.resolver.resolveMetaWithCast(
            {kCinemeta}, u"movie"_s, u"tt1"_s,
            [&result](Result<std::optional<QJsonObject>> answer) { result.emplace(std::move(answer)); });
        QTest::qWait(20);
        call->cancel();
        QVERIFY(QTest::qWaitFor([&result] { return result.has_value(); }, 1000));
        QVERIFY(!result->has_value());
        QCOMPARE(result->error().kind, ErrorKind::Cancelled);
    }

    void manifestsAreAllOrNothing() {
        Fixture f;
        f.transport->json(u"https://cinemeta.test/manifest.json"_s, kCinemeta.manifest);
        f.transport->json(u"https://tmdb.test/manifest.json"_s, kTmdb.manifest);
        const auto both = run<QList<ResolvedManifest>>([&](auto reply) {
            static_cast<void>(f.resolver.fetchManifests(
                {u"https://tmdb.test/manifest.json"_s, u"https://cinemeta.test/manifest.json"_s},
                reply));
        });
        QVERIFY(both.has_value());
        QCOMPARE(both->size(), 2);
        QCOMPARE(both->at(0).manifest.value(u"id"_s).toString(), u"tmdb-addon"_s);

        const auto broken = run<QList<ResolvedManifest>>([&](auto reply) {
            static_cast<void>(f.resolver.fetchManifests(
                {u"https://cinemeta.test/manifest.json"_s, u"https://gone.test/manifest.json"_s},
                reply));
        });
        QVERIFY(!broken.has_value());
        QCOMPARE(broken.error().message,
                 u"could not fetch a valid manifest for https://gone.test/manifest.json"_s);
    }
};

QTEST_GUILESS_MAIN(AddonsTest)
#include "tst_addons.moc"
