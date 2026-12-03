#include "browse/SimilarTitles.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QTest>

using namespace halo::core;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

QJsonObject extra(const QString& name, bool required = false, const QStringList& options = {}) {
    QJsonObject entry{{u"name"_s, name}};
    if (required) {
        entry.insert(u"isRequired"_s, true);
    }
    if (!options.isEmpty()) {
        entry.insert(u"options"_s, QJsonArray::fromStringList(options));
    }
    return entry;
}

QJsonObject catalog(const QString& type, const QString& id, const QJsonArray& extras = {},
                    const QStringList& supported = {}, const QStringList& required = {}) {
    QJsonObject entry{{u"type"_s, type}, {u"id"_s, id}};
    if (!extras.isEmpty()) {
        entry.insert(u"extra"_s, extras);
    }
    if (!supported.isEmpty()) {
        entry.insert(u"extraSupported"_s, QJsonArray::fromStringList(supported));
    }
    if (!required.isEmpty()) {
        entry.insert(u"extraRequired"_s, QJsonArray::fromStringList(required));
    }
    return entry;
}

AddonEntry addon(const QString& id, const QJsonArray& catalogs) {
    AddonEntry entry;
    entry.id = id;
    entry.manifest = QJsonObject{{u"name"_s, u"Addon "_s + id}, {u"catalogs"_s, catalogs}};
    return entry;
}

}  // namespace

class SimilarTitlesTest : public QObject {
    Q_OBJECT

private slots:
    void theFirstAddonThatFiltersThisTypeByTheLeadingGenreWins() {
        const QList<AddonEntry> addons{
            addon(u"a"_s, {catalog(u"series"_s, u"top"_s, {extra(u"genre"_s)})}),
            addon(u"b"_s, {catalog(u"movie"_s, u"top"_s,
                                   {extra(u"genre"_s, false, {u"Drama"_s, u"Comedy"_s})})}),
            addon(u"c"_s, {catalog(u"movie"_s, u"popular"_s, {extra(u"genre"_s)})})};
        const auto picked = pickGenreCatalog(addons, u"movie"_s, {u"Drama"_s});
        QVERIFY(picked.has_value());
        QCOMPARE(*picked, (GenreCatalog{u"b"_s, u"Addon b"_s, u"top"_s, u"Drama"_s}));
    }

    void aCatalogListingItsGenresIsSkippedForOneItDoesNotList() {
        const QList<AddonEntry> addons{addon(
            u"a"_s, {catalog(u"movie"_s, u"top"_s, {extra(u"genre"_s, false, {u"Comedy"_s})})})};
        QVERIFY(!pickGenreCatalog(addons, u"movie"_s, {u"Musical"_s}).has_value());
        const auto picked = pickGenreCatalog(addons, u"movie"_s, {u"Musical"_s, u"Comedy"_s});
        QVERIFY(picked.has_value());
        QCOMPARE(picked->genre, u"Comedy"_s);
    }

    void catalogsNeedingAnotherExtraOrWithNoGenreFilterAreNeverPicked() {
        const QList<AddonEntry> addons{
            addon(u"a"_s, {catalog(u"movie"_s, u"search"_s,
                                   {extra(u"genre"_s), extra(u"search"_s, true)})}),
            addon(u"b"_s, {catalog(u"movie"_s, u"top"_s, {extra(u"skip"_s)})}),
            addon(u"c"_s, {catalog(u"movie"_s, u"legacy"_s, {}, {u"genre"_s}, {u"search"_s})})};
        QVERIFY(!pickGenreCatalog(addons, u"movie"_s, {u"Drama"_s}).has_value());
    }

    void theLegacyExtraSupportedListCountsAsAGenreFilter() {
        const QList<AddonEntry> addons{
            addon(u"a"_s, {catalog(u"movie"_s, u"legacy"_s, {}, {u"genre"_s})})};
        const auto picked = pickGenreCatalog(addons, u"movie"_s, {u"Drama"_s});
        QVERIFY(picked.has_value());
        QCOMPARE(picked->catalogId, u"legacy"_s);
    }
};

QTEST_MAIN(SimilarTitlesTest)
#include "tst_similar_titles.moc"
