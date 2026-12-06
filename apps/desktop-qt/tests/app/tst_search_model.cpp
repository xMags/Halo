#include "FakeBrowser.h"
#include "FakeTransport.h"
#include "models/AppData.h"
#include "models/SearchModel.h"

#include <QJsonObject>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>

using halo::app::AppData;
using halo::app::SearchModel;
using halo::core::MemorySecretStore;
using halo::core::SessionManager;
using halo::testing::FakeBrowser;
using halo::testing::FakeTransport;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

QJsonObject downloadingMagnet() {
    return {{u"id"_s, u"mg_a"_s},          {u"state"_s, u"downloading"_s},
            {u"reason"_s, QJsonValue()},   {u"name"_s, u"x"_s},
            {u"sizeBytes"_s, 0},           {u"progress"_s, 0.38},
            {u"identified"_s, QJsonValue()}};
}

/// Polls for the magnet `mg_a` so far.
qsizetype magnetPolls(const FakeTransport& transport) {
    return std::ranges::count_if(transport.requests, [](const auto& request) {
        return request.method == "GET" && request.url.path().endsWith(u"/magnets/mg_a"_s);
    });
}

}  // namespace

class SearchModelTest : public QObject {
    Q_OBJECT

private:
    QTemporaryDir dir_;

    struct Rig {
        std::shared_ptr<FakeTransport> transport = std::make_shared<FakeTransport>();
        FakeBrowser browser;
        SessionManager manager;
        QSettings settings;
        AppData data;
        SearchModel model;

        explicit Rig(const QString& settingsPath)
            : manager({u"https://halo.test"_s, transport, std::make_shared<MemorySecretStore>(),
                       &browser, {}}),
              settings(settingsPath, QSettings::IniFormat),
              data(manager, settings),
              model(data, settings) {}
    };

    [[nodiscard]] QString path(const QString& name) const { return dir_.filePath(name); }

private slots:
    void initTestCase() { QVERIFY(dir_.isValid()); }

    // A signed link is far longer than any search: it is read and played whole.
    void aLongPastedLinkIsReadWhole() {
        Rig rig(path(u"a.ini"_s));
        const QString link =
            u"https://cdn.test/files/"_s + QString(300, u'a') + u".mkv?signature="_s +
            QString(200, u'f');
        rig.model.setText(link);
        QCOMPARE(rig.model.text(), link);
        QCOMPARE(rig.model.pasted().value(u"kind"_s).toString(), u"webLink"_s);
        QCOMPARE(rig.model.pasted().value(u"url"_s).toString(), link);

        // The same through Enter.
        Rig again(path(u"b.ini"_s));
        again.model.submit(link);
        QCOMPARE(again.model.pasted().value(u"url"_s).toString(), link);
    }

    void aMagnetWithALongNameIsStillAMagnet() {
        Rig rig(path(u"c.ini"_s));
        const QString magnet = u"magnet:?dn="_s + QString(200, u'n') +
                               u"&xt=urn:btih:"_s + QString(40, u'a');
        rig.model.setText(magnet);
        QCOMPARE(rig.model.pasted().value(u"kind"_s).toString(), u"magnet"_s);
    }

    void theNextAccountStartsWithAnEmptySearch() {
        Rig rig(path(u"e.ini"_s));
        rig.manager.activate(SessionManager::Kind::Local);
        rig.model.submit(u"the matrix"_s);
        QVERIFY(!rig.model.idle());
        rig.manager.signOut();
        QVERIFY(rig.model.text().isEmpty());
        QVERIFY(rig.model.idle());
        QVERIFY(rig.model.pasted().isEmpty());

        // A pasted link's card goes too.
        rig.manager.activate(SessionManager::Kind::Local);
        rig.model.setText(u"https://cdn.test/film.mkv"_s);
        QVERIFY(!rig.model.pasted().isEmpty());
        rig.manager.signOut();
        QVERIFY(rig.model.pasted().isEmpty());
    }

    // A magnet's poll already on its way when the viewer cancels does not
    // bring the card back to "getting ready", nor start the polling again.
    void aCancelledMagnetStaysCancelled() {
        Rig rig(path(u"f.ini"_s));
        const QJsonObject downloading{{u"id"_s, u"mg_a"_s},  {u"state"_s, u"downloading"_s},
                                      {u"reason"_s, QJsonValue()}, {u"name"_s, u"x"_s},
                                      {u"sizeBytes"_s, 0},   {u"progress"_s, 0.38},
                                      {u"identified"_s, QJsonValue()}};
        rig.transport->fallback = [downloading](const halo::core::HttpRequest& request) {
            const QString path = request.url.path();
            if (path.endsWith(u"/capabilities"_s)) {
                return FakeTransport::json(
                    200, {{u"magnets"_s, QJsonObject{{u"enabled"_s, true}}}});
            }
            if (path.contains(u"/magnets"_s)) {
                return FakeTransport::json(200, downloading);
            }
            return FakeTransport::text(404, {});
        };
        const auto polls = [&rig] {
            return std::ranges::count_if(rig.transport->requests, [](const auto& request) {
                return request.method == "GET" && request.url.path().endsWith(u"/magnets/mg_a"_s);
            });
        };
        rig.manager.activate(SessionManager::Kind::Local);
        QTRY_VERIFY(rig.data.capabilities.capabilities().magnets);
        rig.model.setText(u"magnet:?xt=urn:btih:"_s + QString(40, u'a'));
        QTRY_COMPARE(rig.model.pasted().value(u"action"_s).toString(), u"cancel"_s);

        // A poll goes out and its answer is held; the viewer cancels meanwhile.
        rig.transport->hold = true;
        QTRY_COMPARE_WITH_TIMEOUT(polls(), 1, 5000);
        rig.model.openPasted();
        const QVariantMap cancelled = rig.model.pasted();
        QVERIFY(cancelled.value(u"action"_s).toString() != u"cancel"_s);
        rig.transport->release();
        QTest::qWait(2500);
        QCOMPARE(rig.model.pasted(), cancelled);
        QCOMPARE(polls(), 1);
        rig.manager.signOut();
        QTest::qWait(50);
    }

    // The server stops offering magnets while a poll is on its way: its
    // answer does not put the downloading card back over "unavailable".
    void aMagnetNoLongerOfferedDropsItsPoll() {
        Rig rig(path(u"g.ini"_s));
        bool offered = true;
        rig.transport->fallback = [&offered](const halo::core::HttpRequest& request) {
            const QString path = request.url.path();
            if (path.endsWith(u"/capabilities"_s)) {
                return FakeTransport::json(
                    200, {{u"magnets"_s, QJsonObject{{u"enabled"_s, offered}}}});
            }
            if (path.contains(u"/magnets"_s)) {
                return FakeTransport::json(200, downloadingMagnet());
            }
            return FakeTransport::text(404, {});
        };
        rig.manager.activate(SessionManager::Kind::Local);
        QTRY_VERIFY(rig.data.capabilities.capabilities().magnets);
        rig.model.setText(u"magnet:?xt=urn:btih:"_s + QString(40, u'a'));
        QTRY_COMPARE(rig.model.pasted().value(u"action"_s).toString(), u"cancel"_s);

        // A poll goes out and its answer is held; then the server says no.
        const auto polls = [&rig] { return magnetPolls(*rig.transport); };
        rig.transport->hold = true;
        QTRY_COMPARE_WITH_TIMEOUT(polls(), 1, 5000);
        rig.transport->hold = false;
        offered = false;
        rig.data.capabilities.refresh();
        QTRY_VERIFY(!rig.data.capabilities.capabilities().magnets);
        const QVariantMap unavailable = rig.model.pasted();
        QVERIFY(unavailable.value(u"action"_s).toString() != u"cancel"_s);
        rig.transport->release();
        QTest::qWait(50);
        QCOMPARE(rig.model.pasted(), unavailable);
        rig.manager.signOut();
        QTest::qWait(50);
    }

    // "Start again" right after Cancel waits for the server to forget the
    // cancelled request, so the forget cannot undo the new one.
    void startingAgainWaitsForTheCancelToLand() {
        Rig rig(path(u"h.ini"_s));
        rig.transport->fallback = [](const halo::core::HttpRequest& request) {
            const QString path = request.url.path();
            if (path.endsWith(u"/capabilities"_s)) {
                return FakeTransport::json(
                    200, {{u"magnets"_s, QJsonObject{{u"enabled"_s, true}}}});
            }
            if (request.method == "DELETE") {
                return FakeTransport::text(204, {});
            }
            if (path.contains(u"/magnets"_s)) {
                return FakeTransport::json(200, downloadingMagnet());
            }
            return FakeTransport::text(404, {});
        };
        const auto adds = [&rig] {
            return std::ranges::count_if(rig.transport->requests, [](const auto& request) {
                return request.method == "POST" && request.url.path().endsWith(u"/magnets"_s);
            });
        };
        rig.manager.activate(SessionManager::Kind::Local);
        QTRY_VERIFY(rig.data.capabilities.capabilities().magnets);
        rig.model.setText(u"magnet:?xt=urn:btih:"_s + QString(40, u'a'));
        QTRY_COMPARE(rig.model.pasted().value(u"action"_s).toString(), u"cancel"_s);
        QCOMPARE(adds(), 1);

        // Cancel: the forget is held on its way.
        rig.transport->hold = true;
        rig.model.openPasted();
        QCOMPARE(rig.model.pasted().value(u"action"_s).toString(), u"retry"_s);
        rig.transport->hold = false;
        // Start again: nothing is added until the forget has landed.
        rig.model.openPasted();
        QTest::qWait(50);
        QCOMPARE(adds(), 1);
        rig.transport->release();
        QTRY_COMPARE(adds(), 2);
        QTRY_COMPARE(rig.model.pasted().value(u"action"_s).toString(), u"cancel"_s);
        rig.manager.signOut();
        QTest::qWait(50);
    }

    void theBoxHoldsNoMoreThanTheLongestLink() {
        Rig rig(path(u"d.ini"_s));
        rig.model.setText(QString(SearchModel::kFieldMaximumLength + 10, u'x'));
        QCOMPARE(rig.model.text().size(), SearchModel::kFieldMaximumLength);
    }
};

QTEST_GUILESS_MAIN(SearchModelTest)
#include "tst_search_model.moc"
