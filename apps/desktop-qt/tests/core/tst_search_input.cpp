#include "search/SearchInput.h"
#include "vectors.h"

#include <QHash>
#include <QJsonArray>
#include <QTest>

using namespace halo::core;
using Qt::Literals::StringLiterals::operator""_s;

// Held to `packages/core/test/vectors/search-input.json`, which the
// TypeScript and Kotlin tests read too.

namespace {

QString fieldOf(const SearchInput& input, const QString& name) {
    if (name == u"kind"_s) {
        return searchInputKindName(input.kind);
    }
    const QHash<QString, QString> fields{
        {u"imdbId"_s, input.imdbId},     {u"personId"_s, input.personId},
        {u"tvdbId"_s, input.tvdbId},     {u"tvdbKind"_s, input.tvdbKind},
        {u"infoHash"_s, input.infoHash}, {u"url"_s, input.url},
        {u"host"_s, input.host},         {u"displayName"_s, input.displayName},
        {u"reason"_s, input.reason}};
    return fields.value(name, u"<unknown field %1>"_s.arg(name));
}

}  // namespace

class SearchInputTest : public QObject {
    Q_OBJECT

private slots:
    void pastedInputReadsAsItsKindWithItsFields() {
        const QJsonArray rows =
            halo::testing::loadVectors(u"search-input.json"_s).value(u"rows"_s).toArray();
        QVERIFY(rows.size() >= 60);
        for (const QJsonValue& rowValue : rows) {
            const QJsonObject row = rowValue.toObject();
            const QString input = row.value(u"input"_s).toString();
            const SearchInput actual = classifySearchInput(input);
            const QString label = input.left(80);
            for (auto it = row.begin(); it != row.end(); ++it) {
                if (it.key() == u"input"_s) {
                    continue;
                }
                const QString got = fieldOf(actual, it.key());
                QVERIFY2(got == it.value().toString(),
                         qPrintable(u"%1: %2 is %3, wanted %4"_s.arg(label, it.key(), got,
                                                                     it.value().toString())));
            }
        }
    }

    void aMagnetKeepsNothingOfItsTrackers() {
        const SearchInput input = classifySearchInput(
            u"magnet:?xt=urn:btih:c12fe1c06bba254a9dc9f519b335aa7c1367a88a&dn=Film&tr=udp%3A%2F%2Ftracker.example%3A1337"_s);
        SearchInput expected;
        expected.kind = SearchInput::Kind::Magnet;
        expected.infoHash = u"c12fe1c06bba254a9dc9f519b335aa7c1367a88a"_s;
        expected.displayName = u"Film"_s;
        QVERIFY(input == expected);
    }

    void emptyInputIsWords() { QVERIFY(classifySearchInput({}) == SearchInput{}); }
};

QTEST_MAIN(SearchInputTest)
#include "tst_search_input.moc"
