#include "navigation/Navigator.h"

#include <QSignalSpy>
#include <QTest>

using halo::app::Navigator;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

QVariantMap detail(const QString& id) {
    return {{u"name"_s, u"detail"_s}, {u"type"_s, u"movie"_s}, {u"id"_s, id}};
}

QVariantMap sheetFor(const QString& videoId) {
    return {{u"videoId"_s, videoId}, {u"title"_s, u"A title"_s}};
}

}  // namespace

class NavigatorTest : public QObject {
    Q_OBJECT

private slots:
    void startsAtHome() {
        const Navigator nav;
        QCOMPARE(nav.screen().value(u"name"_s).toString(), u"home"_s);
        QCOMPARE(nav.section(), u"home"_s);
        QVERIFY(!nav.canPop());
        QVERIFY(!nav.sheetOpen());
        QCOMPARE(nav.depth(), 1);
    }

    void pushAndPopWalkTheStack() {
        Navigator nav;
        const QSignalSpy changed(&nav, &Navigator::screenChanged);
        nav.push(detail(u"tt1"_s));
        nav.push(detail(u"tt2"_s));
        QCOMPARE(changed.count(), 2);
        QCOMPARE(nav.screen().value(u"id"_s).toString(), u"tt2"_s);
        QCOMPARE(nav.section(), u"home"_s);
        QVERIFY(nav.canPop());

        nav.pop();
        QCOMPARE(nav.screen().value(u"id"_s).toString(), u"tt1"_s);
        nav.pop();
        QCOMPARE(nav.screen().value(u"name"_s).toString(), u"home"_s);
        QVERIFY(!nav.canPop());
    }

    void popOnARootKeepsTheRoot() {
        Navigator nav;
        const QSignalSpy changed(&nav, &Navigator::screenChanged);
        nav.pop();
        QCOMPARE(nav.depth(), 1);
        QCOMPARE(changed.count(), 0);
    }

    void replaceSwapsTheTopWithoutGrowing() {
        Navigator nav;
        nav.push(detail(u"tt1"_s));
        nav.replace(detail(u"tt2"_s));
        QCOMPARE(nav.depth(), 2);
        QCOMPARE(nav.screen().value(u"id"_s).toString(), u"tt2"_s);
        nav.pop();
        QCOMPARE(nav.screen().value(u"name"_s).toString(), u"home"_s);
    }

    void setRootClearsPushedScreens() {
        Navigator nav;
        nav.push(detail(u"tt1"_s));
        nav.setRoot(u"library"_s);
        QCOMPARE(nav.depth(), 1);
        QCOMPARE(nav.section(), u"library"_s);
        QCOMPARE(nav.screen().value(u"name"_s).toString(), u"library"_s);
        QVERIFY(!nav.canPop());
    }

    void pushedScreensKeepTheirSection() {
        Navigator nav;
        nav.setRoot(u"downloads"_s);
        nav.push(detail(u"tt1"_s));
        QCOMPARE(nav.section(), u"downloads"_s);
    }

    void unknownSectionsAndNamelessScreensAreRefused() {
        Navigator nav;
        nav.push(detail(u"tt1"_s));
        nav.setRoot(u"detail"_s);
        nav.setRoot(u"nowhere"_s);
        nav.push({{u"id"_s, u"tt9"_s}});
        nav.replace({});
        QCOMPARE(nav.depth(), 2);
        QCOMPARE(nav.screen().value(u"id"_s).toString(), u"tt1"_s);
    }

    void theSheetLivesBesideTheStack() {
        Navigator nav;
        nav.push(detail(u"tt1"_s));
        nav.openSheet(sheetFor(u"tt1"_s));
        QVERIFY(nav.sheetOpen());
        QCOMPARE(nav.sheet().value(u"videoId"_s).toString(), u"tt1"_s);
        // Opening it pushed nothing, and closing it pops nothing.
        QCOMPARE(nav.depth(), 2);
        nav.closeSheet();
        QVERIFY(!nav.sheetOpen());
        QCOMPARE(nav.depth(), 2);
    }

    void everyMoveButReplaceDismissesTheSheet() {
        Navigator nav;
        nav.push(detail(u"tt1"_s));

        nav.openSheet(sheetFor(u"a"_s));
        nav.push(detail(u"tt2"_s));
        QVERIFY(!nav.sheetOpen());

        nav.openSheet(sheetFor(u"b"_s));
        nav.pop();
        QVERIFY(!nav.sheetOpen());

        nav.openSheet(sheetFor(u"c"_s));
        nav.setRoot(u"search"_s);
        QVERIFY(!nav.sheetOpen());

        nav.openSheet(sheetFor(u"d"_s));
        nav.reset();
        QVERIFY(!nav.sheetOpen());
        QCOMPARE(nav.section(), u"home"_s);

        nav.push(detail(u"tt3"_s));
        nav.openSheet(sheetFor(u"e"_s));
        nav.replace(detail(u"tt4"_s));
        QVERIFY(nav.sheetOpen());
    }

    void resetReturnsHome() {
        Navigator nav;
        nav.setRoot(u"settings"_s);
        nav.push(detail(u"tt1"_s));
        nav.reset();
        QCOMPARE(nav.depth(), 1);
        QCOMPARE(nav.section(), u"home"_s);
    }
};

QTEST_APPLESS_MAIN(NavigatorTest)
#include "tst_navigator.moc"
