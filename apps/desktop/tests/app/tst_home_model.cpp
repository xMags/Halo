#include "PlaybackRulesRig.h"
#include "models/HomeModel.h"

#include <QTest>

using halo::app::HomeModel;
using halo::testing::kServer;
using halo::testing::Rig;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

/// Home waits a while for the library and history, which answer nothing here.
constexpr int kHomeMilliseconds = HomeModel::kLocalWaitMilliseconds + 3000;

QJsonObject catalog(const QString& id) {
    return {{u"type"_s, u"movie"_s}, {u"id"_s, id}, {u"name"_s, id}};
}

QJsonObject addon(const QString& id, const QString& manifestId, const QJsonArray& catalogs) {
    return {{u"id"_s, id},
            {u"manifest"_s,
             QJsonObject{{u"id"_s, manifestId}, {u"name"_s, id}, {u"catalogs"_s, catalogs}}},
            {u"position"_s, 0}};
}

/// One film with all the art the carousel waits for.
void answerCatalog(Rig& rig, const QString& addonId, const QString& id, const QString& film) {
    rig.transport->json(
        kServer + u"/catalog?addon=%1&type=movie&id=%2"_s.arg(addonId, id),
        {{u"metas"_s, QJsonArray{QJsonObject{{u"id"_s, film},
                                             {u"type"_s, u"movie"_s},
                                             {u"name"_s, film},
                                             {u"background"_s, u"https://art.test/wide.jpg"_s},
                                             {u"logo"_s, u"https://art.test/logo.png"_s}}}}});
}

void installAddons(Rig& rig, const QJsonArray& addons) {
    rig.transport->json(kServer + u"/addons"_s, {{u"global"_s, QJsonArray()}, {u"user"_s, addons}});
    rig.data.reload();
}

QStringList featuredIds(const HomeModel& home) {
    QStringList ids;
    for (const QVariant& title : home.featured()) {
        ids.append(title.toMap().value(u"id"_s).toString());
    }
    return ids;
}

}  // namespace

class HomeModelTest : public QObject {
    Q_OBJECT

private slots:
    void aCinemetaAnotherAddonProvidesStillLeadsHome() {
        Rig rig;
        QJsonObject copy = addon(u"cinemeta"_s, u"com.linvo.cinemeta"_s, {catalog(u"top"_s)});
        copy.insert(u"providedGlobally"_s, true);
        copy.insert(u"providedBy"_s, u"bundle"_s);
        answerCatalog(rig, u"cinemeta"_s, u"top"_s, u"tt1"_s);
        answerCatalog(rig, u"bundle"_s, u"files"_s, u"tt2"_s);
        installAddons(rig, {copy, addon(u"bundle"_s, u"test.bundle"_s, {catalog(u"files"_s)})});

        HomeModel home(rig.data);
        QTRY_VERIFY_WITH_TIMEOUT(home.featuredSettled() && !home.loading(), kHomeMilliseconds);
        QCOMPARE(featuredIds(home), QStringList{u"tt1"_s});
        // Its shelves stay left out: the add-on that provides it has them.
        QCOMPARE(home.rowCount(), 1);
        QCOMPARE(home.data(home.index(0), HomeModel::SourceRole).toString(), u"BUNDLE"_s);
    }

    void cinemetaLeadsHomeFromBehindEveryShelf() {
        Rig rig;
        QJsonArray many;
        for (int index = 0; index < HomeModel::kMaxShelves; ++index) {
            many.append(catalog(u"list%1"_s.arg(index)));
        }
        answerCatalog(rig, u"cinemeta"_s, u"top"_s, u"tt1"_s);
        installAddons(rig, {addon(u"lists"_s, u"test.lists"_s, many),
                            addon(u"cinemeta"_s, u"com.linvo.cinemeta"_s, {catalog(u"top"_s)})});

        HomeModel home(rig.data);
        QTRY_VERIFY_WITH_TIMEOUT(home.featuredSettled() && !home.loading(), kHomeMilliseconds);
        QCOMPARE(featuredIds(home), QStringList{u"tt1"_s});
    }
};

QTEST_GUILESS_MAIN(HomeModelTest)
#include "tst_home_model.moc"
