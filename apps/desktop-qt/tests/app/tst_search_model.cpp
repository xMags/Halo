#include "FakeBrowser.h"
#include "FakeTransport.h"
#include "models/AppData.h"
#include "models/SearchModel.h"

#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

using halo::app::AppData;
using halo::app::SearchModel;
using halo::core::MemorySecretStore;
using halo::core::SessionManager;
using halo::testing::FakeBrowser;
using halo::testing::FakeTransport;
using Qt::Literals::StringLiterals::operator""_s;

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

    void theBoxHoldsNoMoreThanTheLongestLink() {
        Rig rig(path(u"d.ini"_s));
        rig.model.setText(QString(SearchModel::kFieldMaximumLength + 10, u'x'));
        QCOMPARE(rig.model.text().size(), SearchModel::kFieldMaximumLength);
    }
};

QTEST_GUILESS_MAIN(SearchModelTest)
#include "tst_search_model.moc"
