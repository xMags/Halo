#include "PlaybackRulesRig.h"
#include "auth/AppSession.h"
#include "models/SourcesModel.h"
#include "navigation/LinkOpener.h"
#include "navigation/Navigator.h"

#include <QTest>

using halo::app::AppSession;
using halo::app::LinkOpener;
using halo::app::Navigator;
using halo::app::SourcesModel;
using halo::core::SessionManager;
using halo::testing::kServer;
using halo::testing::Rig;
using halo::testing::streamsUrl;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

const QString kFile = u"Q1w2E3r4T5y6U7i8"_s;
const QString kOtherFile = u"A1s2D3f4G5h6J7k8"_s;
const QString kPlayFilm = u"halo://play/movie/tt1?file="_s + kFile;

QString addressOf(const QString& file) {
    return u"http://nas.test:4810/media/f/%1/token/Film.mkv"_s.arg(file);
}

QJsonObject streams(const QStringList& files) {
    QJsonArray list;
    for (const QString& file : files) {
        list.append(QJsonObject{{u"url"_s, addressOf(file)}, {u"name"_s, u"1080p"_s}});
    }
    const QJsonObject addon{{u"id"_s, u"own"_s}, {u"name"_s, u"My server"_s}};
    return {{u"results"_s, QJsonArray{QJsonObject{{u"addon"_s, addon}, {u"streams"_s, list}}}},
            {u"errors"_s, QJsonArray()}};
}

QString metaUrl(const QString& type, const QString& id) {
    return kServer + u"/meta?type="_s + type + u"&id="_s + id;
}

/// The app a link opens in, with a player that only writes down what it is told.
struct LinkRig : Rig {
    AppSession session{manager};
    Navigator navigator;
    SourcesModel sources{data, prefs};
    QStringList played;
    int stops = 0;
    LinkOpener links{session,
                     data,
                     navigator,
                     sources,
                     {[this](const QVariantMap&, const QVariantMap& source) {
                          played.append(source.value(u"url"_s).toString());
                      },
                      [this] { ++stops; }}};

    LinkRig() : Rig(false) {
        // As the sources sheet does when it opens.
        QObject::connect(&navigator, &Navigator::sheetChanged, &sources, [this] {
            if (navigator.sheetOpen()) {
                sources.load(navigator.sheet());
            }
        });
        const QJsonObject film{{u"id"_s, u"tt1"_s},
                               {u"name"_s, u"Night Ferry"_s},
                               {u"poster"_s, u"https://img.test/1.jpg"_s}};
        transport->json(metaUrl(u"movie"_s, u"tt1"_s), {{u"meta"_s, film}});
    }

    /// Waits for the answers still on their way, which are for parts of this rig.
    ~LinkRig() {
        std::size_t asked = 0;
        do {
            asked = transport->requests.size();
            QTest::qWait(1);
        } while (transport->requests.size() != asked);
    }

    [[nodiscard]] QString screen() const { return navigator.screen().value(u"name"_s).toString(); }
};

}  // namespace

class LinkOpenerTest : public QObject {
    Q_OBJECT

private slots:
    void aTitleOpensOnce() {
        LinkRig rig;
        rig.links.open(u"halo://open/movie/tt1"_s);
        QCOMPARE(rig.screen(), u"detail"_s);
        QCOMPARE(rig.navigator.screen().value(u"id"_s).toString(), u"tt1"_s);
        rig.links.open(u"halo://open/movie/tt1"_s);
        QCOMPARE(rig.navigator.depth(), 2);
        QVERIFY(!rig.navigator.sheetOpen());
    }

    void whatIsNoLinkChangesNothing() {
        LinkRig rig;
        rig.links.open(u"halo://install/movie/tt1"_s);
        QCOMPARE(rig.screen(), u"home"_s);
        QCOMPARE(rig.stops, 0);
    }

    void theFileAskedForPlays() {
        LinkRig rig;
        QVERIFY(rig.ready());
        rig.transport->json(streamsUrl(u"tt1"_s), streams({kOtherFile, kFile}));
        rig.links.open(kPlayFilm);
        QTRY_COMPARE(rig.played, QStringList{addressOf(kFile)});
        QCOMPARE(rig.screen(), u"player"_s);
        QCOMPARE(rig.sources.subject().value(u"title"_s).toString(), u"Night Ferry"_s);
        QVERIFY(!rig.navigator.sheetOpen());
    }

    void aFileNotOfferedLeavesTheChoice() {
        LinkRig rig;
        QVERIFY(rig.ready());
        rig.transport->json(streamsUrl(u"tt1"_s), streams({kOtherFile}));
        rig.links.open(kPlayFilm);
        QTRY_COMPARE(rig.sources.entries().size(), 1);
        QVERIFY(rig.navigator.sheetOpen());
        QVERIFY(rig.played.isEmpty());
    }

    void closingTheSourcesCallsItOff() {
        LinkRig rig;
        QVERIFY(rig.ready());
        rig.transport->hang(streamsUrl(u"tt1"_s));
        rig.links.open(kPlayFilm);
        QTRY_VERIFY(rig.navigator.sheetOpen());
        rig.navigator.closeSheet();
        rig.transport->answerHung(streams({kFile}));
        QTRY_VERIFY(!rig.sources.loading());
        QVERIFY(rig.played.isEmpty());
    }

    void aLinkTakesThePlaceOfWhatPlays() {
        LinkRig rig;
        rig.navigator.push({{u"name"_s, u"player"_s}});
        rig.links.open(u"halo://open/movie/tt1"_s);
        QCOMPARE(rig.stops, 1);
        QCOMPARE(rig.screen(), u"detail"_s);
        QCOMPARE(rig.navigator.below(), u"home"_s);
    }

    void aLinkWaitsForSomeoneToSignIn() {
        LinkRig rig;
        rig.manager.signOut();
        rig.links.open(u"halo://open/movie/tt1"_s);
        QCOMPARE(rig.screen(), u"home"_s);
        rig.manager.activate(SessionManager::Kind::Local);
        QTRY_COMPARE(rig.screen(), u"detail"_s);
    }
};

QTEST_GUILESS_MAIN(LinkOpenerTest)
#include "tst_link_opener.moc"
