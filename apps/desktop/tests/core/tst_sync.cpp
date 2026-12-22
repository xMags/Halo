#include "FakeTransport.h"
#include "addons/TurnedOffAddons.h"
#include "sync/LocalPrefs.h"
#include "sync/Repositories.h"
#include "sync/SyncedSettings.h"
#include "sync/WatchOutbox.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QSignalSpy>
#include <QSize>
#include <QTemporaryDir>
#include <QTest>

#include <cmath>

using namespace halo::core;
using halo::testing::FakeTransport;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

WatchState row(const QString& videoId, double positionSec, qint64 updatedAt) {
    WatchState state;
    state.videoId = videoId;
    state.itemId = u"tt1"_s;
    state.positionSec = positionSec;
    state.durationSec = 3000;
    state.updatedAt = updatedAt;
    return state;
}

QStringList videos(const QList<WatchState>& states) {
    QStringList ids;
    for (const WatchState& state : states) {
        ids.append(state.videoId);
    }
    return ids;
}

template <typename T, typename Start>
Result<T> run(Start start) {
    std::optional<Result<T>> result;
    start([&result](Result<T> answer) { result.emplace(std::move(answer)); });
    static_cast<void>(QTest::qWaitFor([&result] { return result.has_value(); }, 3000));
    return std::move(result).value();
}

/// A signed-in client over a scripted transport.
struct Account {
    std::shared_ptr<FakeTransport> transport = std::make_shared<FakeTransport>();
    HaloClient client{{u"https://halo.test"_s, transport, nullptr, nullptr}};
    BackendSource source = [this]() -> Backend* {
        return &client;
    };
};

}  // namespace

class SyncTest : public QObject {
    Q_OBJECT

private:
    QTemporaryDir dir_;

    QSettings makeSettings(const QString& name = u"settings.ini"_s) {
        return QSettings(dir_.filePath(name), QSettings::IniFormat);
    }

private slots:
    void initTestCase() { QVERIFY(dir_.isValid()); }

    // ------------------------------------------------------------ outbox
    void stagingKeepsOneRowPerVideoTheNewest() {
        const auto pending = WatchOutbox::mergePending({row(u"a"_s, 10, 100), row(u"b"_s, 20, 100)},
                                                       {row(u"a"_s, 30, 200), row(u"b"_s, 5, 50)});
        QCOMPARE(videos(pending), (QStringList{u"b"_s, u"a"_s}));
        QCOMPARE(pending.at(0).positionSec, 20.0);
        QCOMPARE(pending.at(1).positionSec, 30.0);
    }

    void aSentRowIsRemovedAndOneStagedAgainSinceIsKept() {
        const QList<WatchState> sent{row(u"a"_s, 10, 100), row(u"b"_s, 20, 100)};
        const QList<WatchState> pending{row(u"a"_s, 12, 150), row(u"b"_s, 20, 100),
                                        row(u"c"_s, 1, 90)};
        QCOMPARE(videos(WatchOutbox::withoutSettled(pending, sent)), (QStringList{u"a"_s, u"c"_s}));
    }

    void theOutboxIsBoundedDroppingTheOldest() {
        QList<WatchState> many;
        for (int index = 0; index < 250; ++index) {
            many.append(row(u"v%1"_s.arg(index), 10, index + 1));
        }
        const auto pending = WatchOutbox::mergePending({}, many);
        QCOMPARE(pending.size(), WatchOutbox::kMaxPending);
        QCOMPARE(pending.first().videoId, u"v50"_s);
    }

    void stagedRowsSurviveARestartAndGoOutWithTheNextReport() {
        QSettings settings = makeSettings(u"outbox.ini"_s);
        {
            WatchOutbox outbox(settings);
            outbox.stage({row(u"a"_s, 10, 100)});
        }
        settings.sync();
        QSettings reopened = makeSettings(u"outbox.ini"_s);
        WatchOutbox outbox(reopened);
        QCOMPARE(videos(outbox.pending()), QStringList{u"a"_s});

        Account account;
        account.transport->fallback = [](const HttpRequest& request) {
            return FakeTransport::text(200, request.body);
        };
        const auto answer = run<std::optional<QList<WatchState>>>([&](auto reply) {
            static_cast<void>(outbox.report(account.source, {row(u"b"_s, 5, 200)}, reply));
        });
        QVERIFY(answer.has_value());
        QVERIFY(answer->has_value());
        QCOMPARE(videos(**answer), (QStringList{u"a"_s, u"b"_s}));
        // Everything was accepted, so nothing is left.
        QVERIFY(outbox.pending().isEmpty());
    }

    void aFailedReportKeepsEveryRow() {
        QSettings settings = makeSettings(u"outbox2.ini"_s);
        WatchOutbox outbox(settings);
        Account account;
        account.transport->queue.push_back(FakeTransport::networkFailure());
        const auto answer = run<std::optional<QList<WatchState>>>([&](auto reply) {
            static_cast<void>(outbox.report(account.source, {row(u"a"_s, 5, 200)}, reply));
        });
        QVERIFY(!answer.has_value());
        QCOMPARE(videos(outbox.pending()), QStringList{u"a"_s});
    }

    void aReportAnsweredAfterTheAccountChangedSettlesNothing() {
        QSettings settings = makeSettings(u"outbox5.ini"_s);
        WatchOutbox outbox(settings);
        Account account;
        account.transport->hold = true;
        account.transport->fallback = [](const HttpRequest& request) {
            return FakeTransport::text(200, request.body);
        };
        std::optional<Result<std::optional<QList<WatchState>>>> answer;
        static_cast<void>(outbox.report(account.source, {row(u"a"_s, 5, 200)},
                                        [&answer](auto result) { answer.emplace(result); }));
        // Signed out, and the next account staged a row of its own.
        outbox.clear();
        outbox.stage({row(u"a"_s, 9, 100)});
        account.transport->release();
        QTRY_VERIFY_WITH_TIMEOUT(answer.has_value(), 3000);
        QVERIFY(!answer->has_value());
        QCOMPARE(answer->error().kind, ErrorKind::Cancelled);
        QCOMPARE(videos(outbox.pending()), QStringList{u"a"_s});
        QCOMPARE(outbox.pending().front().positionSec, 9.0);
    }

    void rowsAreSentAsTheServerTakesThem() {
        WatchState state = row(u"a"_s, 5, 200);
        state.name = u"  "_s;
        state.poster = u"/poster.jpg"_s;
        WatchState cleaned = WatchOutbox::uploadable(state);
        QVERIFY(!cleaned.name.has_value());
        QVERIFY(!cleaned.poster.has_value());

        state.name = QString(600, u'x');
        state.poster = u"https://img.test/p.jpg"_s;
        state.positionSec = std::nan("");
        state.durationSec = -4;
        cleaned = WatchOutbox::uploadable(state);
        QCOMPARE(cleaned.name->size(), qsizetype{512});
        QCOMPARE(cleaned.poster, std::optional(u"https://img.test/p.jpg"_s));
        QCOMPARE(cleaned.positionSec, 0.0);
        QCOMPARE(cleaned.durationSec, 0.0);

        // A name cut at the limit never keeps half of a character.
        state.name = QString(511, u'x') + QString::fromUcs4(U"\U0001F600");
        QCOMPARE(WatchOutbox::uploadable(state).name->size(), qsizetype{511});
    }

    void rowsTheServerRefusesOutrightAreDroppedOthersKept() {
        QSettings settings = makeSettings(u"outbox6.ini"_s);
        WatchOutbox outbox(settings);
        Account account;
        account.transport->queue.push_back(FakeTransport::text(503, "down"));
        static_cast<void>(run<std::optional<QList<WatchState>>>([&](auto reply) {
            static_cast<void>(outbox.report(account.source, {row(u"a"_s, 5, 200)}, reply));
        }));
        QCOMPARE(videos(outbox.pending()), QStringList{u"a"_s});

        account.transport->queue.push_back(FakeTransport::text(400, "bad row"));
        const auto refused = run<std::optional<QList<WatchState>>>(
            [&](auto reply) { static_cast<void>(outbox.report(account.source, {}, reply)); });
        QVERIFY(!refused.has_value());
        QVERIFY(outbox.pending().isEmpty());
    }

    // One row the server will not take never costs the rows it does take.
    void onlyTheRowsRefusedOnTheirOwnAreDropped() {
        QSettings settings = makeSettings(u"outbox7.ini"_s);
        WatchOutbox outbox(settings);
        Account account;
        // The server refuses any request that carries the row for "bad".
        account.transport->fallback = [](const HttpRequest& request) {
            return request.body.contains("\"bad\"") ? FakeTransport::text(422, "bad row")
                                                      : FakeTransport::text(200, request.body);
        };
        outbox.stage({row(u"a"_s, 5, 100), row(u"bad"_s, 5, 110), row(u"c"_s, 5, 120),
                      row(u"d"_s, 5, 130)});
        const auto answer = run<std::optional<QList<WatchState>>>(
            [&](auto reply) { static_cast<void>(outbox.report(account.source, {}, reply)); });
        QVERIFY(answer.has_value());
        QVERIFY(outbox.pending().isEmpty());
        // Every good row reached the server.
        QStringList sent;
        for (const HttpRequest& request : account.transport->requests) {
            if (request.body.contains("\"bad\"")) {
                continue;
            }
            for (const QString& video : {u"a"_s, u"c"_s, u"d"_s}) {
                if (request.body.contains("\"" + video.toLatin1() + "\"")) {
                    sent.append(video);
                }
            }
        }
        sent.sort();
        QCOMPARE(sent, (QStringList{u"a"_s, u"c"_s, u"d"_s}));
    }

    // A network failure part-way keeps what was not accepted yet.
    void aFailureWhileSplittingKeepsTheRowsNotSent() {
        QSettings settings = makeSettings(u"outbox8.ini"_s);
        WatchOutbox outbox(settings);
        Account account;
        outbox.stage({row(u"a"_s, 5, 100), row(u"b"_s, 5, 110)});
        account.transport->queue.push_back(FakeTransport::text(413, "too large"));
        account.transport->queue.push_back(FakeTransport::text(200, "[]"));
        account.transport->queue.push_back(FakeTransport::networkFailure());
        const auto answer = run<std::optional<QList<WatchState>>>(
            [&](auto reply) { static_cast<void>(outbox.report(account.source, {}, reply)); });
        QVERIFY(!answer.has_value());
        QCOMPARE(videos(outbox.pending()), QStringList{u"b"_s});
    }

    void anEmptyReportWithNothingWaitingSendsNothing() {
        QSettings settings = makeSettings(u"outbox3.ini"_s);
        WatchOutbox outbox(settings);
        Account account;
        const auto answer = run<std::optional<QList<WatchState>>>(
            [&](auto reply) { static_cast<void>(outbox.report(account.source, {}, reply)); });
        QVERIFY(answer.has_value());
        QVERIFY(!answer->has_value());
        QCOMPARE(account.transport->requests.size(), size_t{0});
    }

    void aDamagedOutboxStagesNothing() {
        QSettings settings = makeSettings(u"outbox4.ini"_s);
        settings.setValue(
            u"outbox/watchStates"_s,
            QByteArray(
                "[{\"videoId\": 1}, 5, {\"videoId\":\"a\",\"itemId\":\"i\",\"updatedAt\":3}]"));
        WatchOutbox outbox(settings);
        QCOMPARE(videos(outbox.pending()), QStringList{u"a"_s});
        settings.setValue(u"outbox/watchStates"_s, QByteArray("not json"));
        QVERIFY(outbox.pending().isEmpty());
    }

    // ------------------------------------------------------------- prefs
    void prefsStartAtTheirDefaultsAndPersist() {
        QSettings settings = makeSettings(u"prefs.ini"_s);
        {
            LocalPrefs prefs(settings);
            QCOMPARE(prefs.theme(), ThemeChoice::Dark);
            QVERIFY(prefs.hardwareDecoding());
            QVERIFY(prefs.resumePlayback());
            QVERIFY(prefs.subtitleTrackStyling());
            QVERIFY(prefs.discordPresence());
            QVERIFY(prefs.qualityBadge());
            QVERIFY(!prefs.fillPicture());
            QCOMPARE(prefs.measuredLineMbps(), 0.0);

            QSignalSpy changed(&prefs, &LocalPrefs::changed);
            prefs.setTheme(ThemeChoice::System);
            prefs.setTheme(ThemeChoice::System);
            prefs.setHardwareDecoding(false);
            prefs.setQualityBadge(false);
            prefs.setMeasuredLineMbps(250.5);
            // A repeated value is no change.
            QCOMPARE(changed.count(), 4);
            QCOMPARE(changed.at(0).at(0).toString(), u"theme"_s);
        }
        settings.sync();
        QSettings reopened = makeSettings(u"prefs.ini"_s);
        const LocalPrefs prefs(reopened);
        QCOMPARE(prefs.theme(), ThemeChoice::System);
        QVERIFY(!prefs.hardwareDecoding());
        QVERIFY(!prefs.qualityBadge());
        QCOMPARE(prefs.measuredLineMbps(), 250.5);
        QVERIFY(prefs.windowSize().isEmpty());
    }

    void prefsKeepAUsableWindowSizeOnly() {
        QSettings settings = makeSettings(u"window.ini"_s);
        {
            LocalPrefs prefs(settings);
            prefs.setWindowSize({1500, 900});
            QCOMPARE(prefs.windowSize(), QSize(1500, 900));
            // Too small on one side: nothing is kept.
            prefs.setWindowSize({1500, 100});
            QVERIFY(prefs.windowSize().isEmpty());
            prefs.setWindowSize({1400, 850});
        }
        settings.sync();
        QSettings reopened = makeSettings(u"window.ini"_s);
        QCOMPARE(LocalPrefs(reopened).windowSize(), QSize(1400, 850));
        reopened.setValue(u"prefs/windowSize"_s, u"wide"_s);
        QVERIFY(LocalPrefs(reopened).windowSize().isEmpty());
        reopened.setValue(u"prefs/windowSize"_s, u"99999x900"_s);
        QVERIFY(LocalPrefs(reopened).windowSize().isEmpty());
    }

    void prefsKeepOneOfTheSeekSteps() {
        QSettings settings = makeSettings(u"seek.ini"_s);
        {
            LocalPrefs prefs(settings);
            QCOMPARE(prefs.seekStepSeconds(), 10);
            prefs.setSeekStepSeconds(30);
            QCOMPARE(prefs.seekStepSeconds(), 30);
            // Not a step offered: the default.
            prefs.setSeekStepSeconds(7);
            QCOMPARE(prefs.seekStepSeconds(), 10);
            prefs.setSeekStepSeconds(5);
        }
        settings.sync();
        QSettings reopened = makeSettings(u"seek.ini"_s);
        QCOMPARE(LocalPrefs(reopened).seekStepSeconds(), 5);
        reopened.setValue(u"prefs/seekStepSeconds"_s, u"lots"_s);
        QCOMPARE(LocalPrefs(reopened).seekStepSeconds(), 10);
    }

    void prefsKeepOneOfTheInterfaceScales() {
        QSettings settings = makeSettings(u"scale.ini"_s);
        {
            LocalPrefs prefs(settings);
            QCOMPARE(prefs.interfaceScale(), 100);
            prefs.setInterfaceScale(125);
            QCOMPARE(prefs.interfaceScale(), 125);
            // Not a size offered (a hand-edited store, a smaller one): the default.
            prefs.setInterfaceScale(90);
            QCOMPARE(prefs.interfaceScale(), 100);
            prefs.setInterfaceScale(200);
        }
        settings.sync();
        QSettings reopened = makeSettings(u"scale.ini"_s);
        QCOMPARE(LocalPrefs(reopened).interfaceScale(), 200);
        reopened.setValue(u"prefs/interfaceScale"_s, u"1000"_s);
        QCOMPARE(LocalPrefs(reopened).interfaceScale(), 100);
    }

    void aLineReadingIsKeptWithinBounds() {
        QSettings settings = makeSettings(u"prefs2.ini"_s);
        LocalPrefs prefs(settings);
        prefs.setMeasuredLineMbps(1e9);
        QCOMPARE(prefs.measuredLineMbps(), LocalPrefs::kMaxLineMbps);
        prefs.setMeasuredLineMbps(-5);
        QCOMPARE(prefs.measuredLineMbps(), 0.0);
        prefs.setMeasuredLineMbps(std::numeric_limits<double>::quiet_NaN());
        QCOMPARE(prefs.measuredLineMbps(), 0.0);
    }

    void unusableStoredValuesReadAsDefaults() {
        QSettings settings = makeSettings(u"prefs3.ini"_s);
        settings.setValue(u"prefs/theme"_s, u"neon"_s);
        settings.setValue(u"prefs/measuredLineMbps"_s, u"fast"_s);
        settings.setValue(u"prefs/fillPicture"_s, u"maybe"_s);
        const LocalPrefs prefs(settings);
        QCOMPARE(prefs.theme(), ThemeChoice::Dark);
        QCOMPARE(prefs.measuredLineMbps(), 0.0);
        QVERIFY(!prefs.fillPicture());
    }

    // ---------------------------------------------------------- settings
    void settingsAreReadAndMirrored() {
        QSettings settings = makeSettings(u"s1.ini"_s);
        Account account;
        qint64 clock = 1000;
        SyncedSettings synced(settings, account.source, [&clock] { return clock; });
        QVERIFY(!synced.loaded());
        account.transport->queue.push_back(FakeTransport::json(
            200, {{u"value"_s, QJsonObject{{u"preferredAudioLang"_s, u"eng"_s}}},
                  {u"updatedAt"_s, 500}}));
        QSignalSpy loaded(&synced, &SyncedSettings::loadedChanged);
        synced.load();
        QTRY_COMPARE_WITH_TIMEOUT(loaded.count(), 1, 3000);
        QCOMPARE(synced.value().value(u"preferredAudioLang"_s).toString(), u"eng"_s);

        // The server goes away: a new start reads the mirror instead.
        SyncedSettings next(settings, account.source, [&clock] { return clock; });
        account.transport->queue.push_back(FakeTransport::networkFailure());
        next.load();
        QTRY_VERIFY_WITH_TIMEOUT(next.loaded(), 3000);
        QCOMPARE(next.value().value(u"preferredAudioLang"_s).toString(), u"eng"_s);
    }

    void withNeitherServerNorMirrorTheSettingsStayUnknown() {
        QSettings settings = makeSettings(u"s2.ini"_s);
        Account account;
        SyncedSettings synced(settings, account.source);
        account.transport->queue.push_back(FakeTransport::networkFailure());
        synced.load();
        QTRY_VERIFY_WITH_TIMEOUT(synced.loaded(), 3000);
        QVERIFY(!synced.payload().has_value());
        const auto saved =
            run<std::monostate>([&](auto reply) { synced.update({{u"a"_s, 1}}, reply); });
        QVERIFY(!saved.has_value());
        // Nothing was sent: one field must never stand in for the document.
        QCOMPARE(account.transport->requests.size(), size_t{1});
    }

    void anUpdateMergesAtOnceAndSendsTheWholeDocument() {
        QSettings settings = makeSettings(u"s3.ini"_s);
        Account account;
        qint64 clock = 1000;
        SyncedSettings synced(settings, account.source, [&clock] { return ++clock; });
        account.transport->queue.push_back(FakeTransport::json(
            200, {{u"value"_s, QJsonObject{{u"a"_s, 1}, {u"b"_s, 2}}}, {u"updatedAt"_s, 10}}));
        synced.load();
        QTRY_VERIFY_WITH_TIMEOUT(synced.loaded(), 3000);

        account.transport->fallback = [](const HttpRequest& request) {
            return FakeTransport::text(200, request.body);
        };
        // A null clears a preference; two updates in a row build on each other.
        std::optional<Result<std::monostate>> first;
        std::optional<Result<std::monostate>> second;
        synced.update({{u"a"_s, QJsonValue::Null}, {u"c"_s, 3}},
                      [&first](auto r) { first.emplace(std::move(r)); });
        QCOMPARE(synced.value(), (QJsonObject{{u"b"_s, 2}, {u"c"_s, 3}}));
        synced.update({{u"d"_s, 4}}, [&second](auto r) { second.emplace(std::move(r)); });
        QTRY_VERIFY_WITH_TIMEOUT(first.has_value() && second.has_value(), 3000);
        QVERIFY(first->has_value() && second->has_value());

        const QJsonObject lastBody =
            QJsonDocument::fromJson(account.transport->requests.back().body).object();
        QCOMPARE(lastBody.value(u"value"_s).toObject(),
                 (QJsonObject{{u"b"_s, 2}, {u"c"_s, 3}, {u"d"_s, 4}}));
        QCOMPARE(synced.value(), (QJsonObject{{u"b"_s, 2}, {u"c"_s, 3}, {u"d"_s, 4}}));
    }

    void anOlderEchoNeverRollsBackANewerWrite() {
        QSettings settings = makeSettings(u"s4.ini"_s);
        Account account;
        qint64 clock = 1000;
        SyncedSettings synced(settings, account.source, [&clock] { return clock += 10; });
        account.transport->queue.push_back(
            FakeTransport::json(200, {{u"value"_s, QJsonObject{}}, {u"updatedAt"_s, 1}}));
        synced.load();
        QTRY_VERIFY_WITH_TIMEOUT(synced.loaded(), 3000);
        // The server answers with a stale document.
        account.transport->queue.push_back(FakeTransport::json(
            200, {{u"value"_s, QJsonObject{{u"old"_s, true}}}, {u"updatedAt"_s, 5}}));
        const auto saved =
            run<std::monostate>([&](auto reply) { synced.update({{u"new"_s, true}}, reply); });
        QVERIFY(saved.has_value());
        QCOMPARE(synced.value(), (QJsonObject{{u"new"_s, true}}));
    }

    void aFailedSaveReadsTheServerAgain() {
        QSettings settings = makeSettings(u"s5.ini"_s);
        Account account;
        SyncedSettings synced(settings, account.source);
        account.transport->queue.push_back(FakeTransport::json(
            200, {{u"value"_s, QJsonObject{{u"a"_s, 1}}}, {u"updatedAt"_s, 1}}));
        synced.load();
        QTRY_VERIFY_WITH_TIMEOUT(synced.loaded(), 3000);
        account.transport->queue.push_back(FakeTransport::text(500, "no"));
        // The read that follows the failure brings the server's truth back,
        // although it is older than the change that was not saved.
        account.transport->queue.push_back(FakeTransport::json(
            200, {{u"value"_s, QJsonObject{{u"a"_s, 1}}}, {u"updatedAt"_s, 1}}));
        const auto saved =
            run<std::monostate>([&](auto reply) { synced.update({{u"b"_s, 2}}, reply); });
        QVERIFY(!saved.has_value());
        QTRY_COMPARE_WITH_TIMEOUT(synced.value(), (QJsonObject{{u"a"_s, 1}}), 3000);

        // The refused field is not carried into the next save.
        account.transport->queue.push_back(FakeTransport::json(
            200, {{u"value"_s, QJsonObject{{u"a"_s, 1}, {u"c"_s, 3}}}, {u"updatedAt"_s, 2}}));
        QVERIFY(run<std::monostate>([&](auto reply) {
                    synced.update({{u"c"_s, 3}}, reply);
                }).has_value());
        const QJsonObject lastBody =
            QJsonDocument::fromJson(account.transport->requests.back().body).object();
        QCOMPARE(lastBody.value(u"value"_s).toObject(), (QJsonObject{{u"a"_s, 1}, {u"c"_s, 3}}));
    }

    void aFailedSaveThatCannotReadTheServerFallsBackToTheMirror() {
        QSettings settings = makeSettings(u"s5b.ini"_s);
        Account account;
        SyncedSettings synced(settings, account.source);
        account.transport->queue.push_back(FakeTransport::json(
            200, {{u"value"_s, QJsonObject{{u"a"_s, 1}}}, {u"updatedAt"_s, 1}}));
        synced.load();
        QTRY_VERIFY_WITH_TIMEOUT(synced.loaded(), 3000);
        account.transport->queue.push_back(FakeTransport::networkFailure());
        account.transport->queue.push_back(FakeTransport::networkFailure());
        const auto saved =
            run<std::monostate>([&](auto reply) { synced.update({{u"b"_s, 2}}, reply); });
        QVERIFY(!saved.has_value());
        QTRY_COMPARE_WITH_TIMEOUT(synced.value(), (QJsonObject{{u"a"_s, 1}}), 3000);
    }

    // Save 1 is refused, save 2 is accepted, then the re-read save 1 asked
    // for answers with what the server held before save 2: it gives way.
    void aLateReReadNeverRollsBackALaterSave() {
        QSettings settings = makeSettings(u"s5c.ini"_s);
        Account account;
        qint64 clock = 0;
        SyncedSettings synced(settings, account.source, [&clock] { return clock += 10; });
        account.transport->queue.push_back(FakeTransport::json(
            200, {{u"value"_s, QJsonObject{{u"a"_s, 1}}}, {u"updatedAt"_s, 1}}));
        synced.load();
        QTRY_VERIFY_WITH_TIMEOUT(synced.loaded(), 3000);

        account.transport->hold = true;
        account.transport->queue.push_back(FakeTransport::networkFailure());
        account.transport->queue.push_back(FakeTransport::json(
            200, {{u"value"_s, QJsonObject{{u"a"_s, 1}}}, {u"updatedAt"_s, 1}}));
        account.transport->queue.push_back(FakeTransport::json(
            200, {{u"value"_s, QJsonObject{{u"a"_s, 1}, {u"c"_s, 3}}}, {u"updatedAt"_s, 500}}));
        std::optional<Result<std::monostate>> first;
        synced.update({{u"b"_s, 2}}, [&first](auto answer) { first.emplace(answer); });
        // Save 1 is refused; its re-read is sent and held.
        account.transport->release();
        QTRY_VERIFY_WITH_TIMEOUT(first.has_value(), 3000);
        QVERIFY(!first->has_value());
        QVERIFY(run<std::monostate>([&](auto reply) {
                    synced.update({{u"c"_s, 3}}, reply);
                }).has_value());
        QCOMPARE(synced.value(), (QJsonObject{{u"a"_s, 1}, {u"c"_s, 3}}));
        // The re-read answers last, with the older value.
        account.transport->release();
        QTest::qWait(50);
        QCOMPARE(synced.value(), (QJsonObject{{u"a"_s, 1}, {u"c"_s, 3}}));
        // Nor does the copy kept for a start without the server.
        SyncedSettings offline(settings, account.source, [&clock] { return clock += 10; });
        account.transport->queue.push_back(FakeTransport::networkFailure());
        offline.load();
        QTRY_VERIFY_WITH_TIMEOUT(offline.loaded(), 3000);
        QCOMPARE(offline.value(), (QJsonObject{{u"a"_s, 1}, {u"c"_s, 3}}));
    }

    // Two quick changes: the server takes the first, the second fails and
    // so does the read after it. The screen falls back to what the server
    // took, not to the copy from before both.
    void aSaveTheServerTookOutlivesAFailedSaveAfterIt() {
        QSettings settings = makeSettings(u"s5d.ini"_s);
        Account account;
        qint64 clock = 0;
        SyncedSettings synced(settings, account.source, [&clock] { return clock += 10; });
        account.transport->queue.push_back(FakeTransport::json(
            200, {{u"value"_s, QJsonObject{{u"a"_s, 1}}}, {u"updatedAt"_s, 1}}));
        synced.load();
        QTRY_VERIFY_WITH_TIMEOUT(synced.loaded(), 3000);

        // The first save's echo is older than the second change on screen.
        account.transport->queue.push_back(FakeTransport::json(
            200, {{u"value"_s, QJsonObject{{u"a"_s, 1}, {u"b"_s, 2}}}, {u"updatedAt"_s, 20}}));
        account.transport->queue.push_back(FakeTransport::networkFailure());
        account.transport->queue.push_back(FakeTransport::networkFailure());
        std::optional<Result<std::monostate>> first;
        std::optional<Result<std::monostate>> second;
        synced.update({{u"b"_s, 2}}, [&first](auto answer) { first.emplace(answer); });
        synced.update({{u"c"_s, 3}}, [&second](auto answer) { second.emplace(answer); });
        QTRY_VERIFY_WITH_TIMEOUT(first.has_value() && second.has_value(), 3000);
        QVERIFY(first->has_value());
        QVERIFY(!second->has_value());
        QTRY_COMPARE_WITH_TIMEOUT(synced.value(), (QJsonObject{{u"a"_s, 1}, {u"b"_s, 2}}), 3000);
    }

    void aChangeOfAccountForgetsEverythingAndDropsLateAnswers() {
        QSettings settings = makeSettings(u"s6.ini"_s);
        Account account;
        SyncedSettings synced(settings, account.source);
        account.transport->hold = true;
        account.transport->queue.push_back(FakeTransport::json(
            200, {{u"value"_s, QJsonObject{{u"a"_s, 1}}}, {u"updatedAt"_s, 1}}));
        synced.load();
        synced.reset();
        account.transport->release();
        QTest::qWait(50);
        QVERIFY(!synced.payload().has_value());
        QVERIFY(!settings.contains(u"mirror/settings"_s));
    }

    // ----------------------------------------------------------- library
    void theLibraryHidesItsTombstonesAndKeepsThemOnTheServer() {
        Account account;
        LibraryRepository library(account.source);
        account.transport->queue.push_back(FakeTransport::json(200, {}));  // unused placeholder
        account.transport->queue.clear();
        QJsonArray list{
            QJsonObject{{u"id"_s, u"movie:a"_s},
                        {u"type"_s, u"movie"_s},
                        {u"name"_s, u"A"_s},
                        {u"addedAt"_s, 1},
                        {u"updatedAt"_s, 1}},
            QJsonObject{{u"id"_s, u"movie:b"_s},
                        {u"type"_s, u"movie"_s},
                        {u"name"_s, u"B"_s},
                        {u"addedAt"_s, 1},
                        {u"updatedAt"_s, 2},
                        {u"removedAt"_s, 2}},
        };
        account.transport->queue.push_back(FakeTransport::text(200, QJsonDocument(list).toJson()));
        QVERIFY(run<std::monostate>([&](auto reply) { library.refresh(reply); }).has_value());
        QCOMPARE(library.all().size(), 2);
        QCOMPARE(library.visible().size(), 1);
        QVERIFY(library.contains(u"movie:a"_s));
        QVERIFY(!library.contains(u"movie:b"_s));

        // Removing sends a tombstone, and the server's list replaces ours.
        account.transport->fallback = [](const HttpRequest& request) {
            return FakeTransport::text(200, request.body);
        };
        QVERIFY(run<std::monostate>([&](auto reply) {
                    library.remove(u"movie:a"_s, 5000, reply);
                }).has_value());
        const QJsonArray sent =
            QJsonDocument::fromJson(account.transport->requests.back().body).array();
        QCOMPARE(sent.size(), 1);
        QCOMPARE(sent[0].toObject().value(u"removedAt"_s).toInt(), 5000);
        QCOMPARE(sent[0].toObject().value(u"updatedAt"_s).toInt(), 5000);
        QVERIFY(!library.contains(u"movie:a"_s));
    }

    void addingATitleStampsItAndRemovingWhatIsNotThereDoesNothing() {
        const LibraryItem item =
            LibraryRepository::itemFromMeta(QJsonObject{{u"id"_s, u"tt1"_s},
                                                        {u"type"_s, u"movie"_s},
                                                        {u"name"_s, u"Film"_s},
                                                        {u"poster"_s, u"https://p"_s}},
                                            7);
        QCOMPARE(item.id, u"movie:tt1"_s);
        QCOMPARE(item.addedAt, qint64{7});
        QCOMPARE(item.poster, std::optional<QString>(u"https://p"_s));

        Account account;
        LibraryRepository library(account.source);
        QVERIFY(run<std::monostate>([&](auto reply) {
                    library.remove(u"movie:none"_s, 1, reply);
                }).has_value());
        QCOMPARE(account.transport->requests.size(), size_t{0});
    }

    void signedOutRepositoriesFailWithoutAskingAnyone() {
        LibraryRepository library([] { return nullptr; });
        const auto result = run<std::monostate>([&](auto reply) { library.refresh(reply); });
        QVERIFY(!result.has_value());
        QCOMPARE(result.error().kind, ErrorKind::Unauthorized);
    }

    void aLateAnswerAfterAChangeOfAccountIsDropped() {
        Account account;
        LibraryRepository library(account.source);
        account.transport->hold = true;
        account.transport->queue.push_back(FakeTransport::text(
            200,
            QJsonDocument(QJsonArray{QJsonObject{{u"id"_s, u"movie:a"_s}, {u"type"_s, u"movie"_s}}})
                .toJson()));
        library.refresh();
        library.reset();
        account.transport->release();
        QTest::qWait(50);
        QVERIFY(library.all().isEmpty());
    }

    // -------------------------------------------------------- the rest
    void capabilitiesReadAsOffUntilAndUnlessAnswered() {
        Account account;
        CapabilitiesRepository repository(account.source);
        QVERIFY(!repository.capabilities().people);
        account.transport->queue.push_back(FakeTransport::json(
            200, {{u"people"_s, true},
                  {u"lookup"_s, true},
                  {u"magnets"_s, QJsonObject{{u"enabled"_s, false}, {u"cachedOnly"_s, true}}}}));
        QSignalSpy changed(&repository, &CapabilitiesRepository::changed);
        repository.refresh();
        QTRY_COMPARE_WITH_TIMEOUT(changed.count(), 1, 3000);
        QVERIFY(repository.capabilities().people);
        QVERIFY(repository.capabilities().lookup);
        QVERIFY(!repository.capabilities().magnets);

        QCOMPARE(readCapabilities({}), Capabilities{});
        QVERIFY(readCapabilities(
                    {{u"magnets"_s, QJsonObject{{u"enabled"_s, true}, {u"cachedOnly"_s, false}}}})
                    .magnets);
        QVERIFY(!readCapabilities(
                     {{u"magnets"_s, QJsonObject{{u"enabled"_s, true}, {u"cachedOnly"_s, false}}}})
                     .magnetsCachedOnly);
    }

    void metaIsAskedForOnceAtATimeAndRememberedForAWhile() {
        Account account;
        qint64 clock = 0;
        MetaCache cache(account.source, [&clock] { return clock; });
        account.transport->hold = true;
        account.transport->fallback = [](const HttpRequest&) {
            return FakeTransport::json(200, {{u"meta"_s, QJsonObject{{u"name"_s, u"Dune"_s}}}});
        };
        int answers = 0;
        for (int index = 0; index < 3; ++index) {
            cache.get(u"movie"_s, u"tt1"_s, [&answers](Result<QJsonObject> answer) {
                if (answer) {
                    ++answers;
                }
            });
        }
        account.transport->release();
        QTRY_COMPARE_WITH_TIMEOUT(answers, 3, 3000);
        QCOMPARE(account.transport->requests.size(), size_t{1});

        // Within its lifetime the answer comes from memory...
        clock = MetaCache::kLifetimeMilliseconds - 1;
        QVERIFY(run<QJsonObject>([&](auto reply) {
                    cache.get(u"movie"_s, u"tt1"_s, reply);
                }).has_value());
        QCOMPARE(account.transport->requests.size(), size_t{1});
        // ...and after it, it is asked for again.
        clock = MetaCache::kLifetimeMilliseconds + 1;
        QVERIFY(run<QJsonObject>([&](auto reply) {
                    cache.get(u"movie"_s, u"tt1"_s, reply);
                }).has_value());
        QCOMPARE(account.transport->requests.size(), size_t{2});
    }

    void aFailedMetaRequestIsNotRemembered() {
        Account account;
        MetaCache cache(account.source);
        account.transport->queue.push_back(FakeTransport::text(404, "none"));
        QVERIFY(!run<QJsonObject>([&](auto reply) {
                     cache.get(u"movie"_s, u"x"_s, reply);
                 }).has_value());
        account.transport->queue.push_back(FakeTransport::json(200, {{u"meta"_s, QJsonObject{}}}));
        QVERIFY(run<QJsonObject>([&](auto reply) {
                    cache.get(u"movie"_s, u"x"_s, reply);
                }).has_value());
        QCOMPARE(account.transport->requests.size(), size_t{2});
    }

    // Signed out with a title still on its way: whoever asked is told, and
    // asks again afterwards instead of waiting for good.
    void aResetAnswersEveryoneStillWaiting() {
        Account account;
        MetaCache cache(account.source);
        account.transport->hold = true;
        account.transport->queue.push_back(FakeTransport::json(200, {{u"meta"_s, QJsonObject{}}}));
        std::optional<Result<QJsonObject>> first;
        std::optional<Result<QJsonObject>> second;
        cache.get(u"movie"_s, u"tt1"_s, [&first](auto answer) { first.emplace(answer); });
        cache.get(u"movie"_s, u"tt1"_s, [&second](auto answer) { second.emplace(answer); });
        cache.reset();
        QTRY_VERIFY(first.has_value() && second.has_value());
        QCOMPARE(first->error().kind, ErrorKind::Cancelled);
        QCOMPARE(second->error().kind, ErrorKind::Cancelled);
        account.transport->release();
        // A new request goes out: nothing of the old one is waited on.
        account.transport->queue.push_back(FakeTransport::json(200, {{u"meta"_s, QJsonObject{}}}));
        QVERIFY(run<QJsonObject>([&](auto reply) {
                    cache.get(u"movie"_s, u"tt1"_s, reply);
                }).has_value());
    }

    void addonsAreReadAndTheOwnListIsReplaced() {
        Account account;
        AddonRepository addons(account.source);
        const QJsonObject entry{{u"id"_s, u"a1"_s},
                                {u"manifest"_s, QJsonObject{{u"name"_s, u"A"_s}}},
                                {u"position"_s, 0}};
        account.transport->queue.push_back(FakeTransport::json(
            200, {{u"global"_s, QJsonArray{entry}}, {u"user"_s, QJsonArray()}}));
        QVERIFY(run<std::monostate>([&](auto reply) { addons.refresh(reply); }).has_value());
        QCOMPARE(addons.addons().global.size(), 1);
        QVERIFY(addons.addons().user.isEmpty());

        account.transport->queue.push_back(
            FakeTransport::text(200, QJsonDocument(QJsonArray{entry}).toJson()));
        QVERIFY(run<std::monostate>([&](auto reply) {
                    addons.setOwn({u"https://a/manifest.json"_s}, reply);
                }).has_value());
        QCOMPARE(addons.addons().user.size(), 1);
        QCOMPARE(addons.addons().global.size(), 1);
    }

    void theViewerTakesAnAddonForEveryoneOffTheirOwnHome() {
        Account account;
        AddonRepository addons(account.source);
        const QJsonArray catalogs{QJsonObject{{u"type"_s, u"movie"_s}, {u"id"_s, u"top"_s}}};
        const auto entry = [&catalogs](const QString& id) {
            return QJsonObject{{u"id"_s, id},
                               {u"manifest"_s, QJsonObject{{u"name"_s, id}, {u"catalogs"_s, catalogs}}},
                               {u"position"_s, 0}};
        };
        account.transport->queue.push_back(FakeTransport::json(
            200, {{u"global"_s, QJsonArray{entry(u"g1"_s), entry(u"g2"_s)}},
                  {u"user"_s, QJsonArray{entry(u"u1"_s)}}}));
        QVERIFY(run<std::monostate>([&](auto reply) { addons.refresh(reply); }).has_value());

        QSignalSpy changed(&addons, &AddonRepository::changed);
        // An own add-on's id in the list is no add-on for everyone: it stays.
        addons.setHiddenGlobalCatalogs({u"g2"_s, u"u1"_s});
        QCOMPARE(changed.size(), 1);
        addons.setHiddenGlobalCatalogs({u"g2"_s, u"u1"_s});
        QCOMPARE(changed.size(), 1);
        const QList<AddonEntry> effective = addons.effective();
        QCOMPARE(effective.size(), 3);
        QCOMPARE(effective.at(0).manifest.value(u"catalogs"_s).toArray(), catalogs);
        // Still there, for its streams and subtitles; only its catalogs go.
        QCOMPARE(effective.at(1).id, u"g2"_s);
        QVERIFY(effective.at(1).manifest.value(u"catalogs"_s).toArray().isEmpty());
        QCOMPARE(effective.at(2).manifest.value(u"catalogs"_s).toArray(), catalogs);
        // What the server sent is untouched.
        QCOMPARE(addons.addons().global.at(1).manifest.value(u"catalogs"_s).toArray(), catalogs);

        addons.reset();
        QVERIFY(addons.hiddenGlobalCatalogs().isEmpty());
    }

    void onlyCinemetaFeedsTheFeaturedCarousel() {
        Account account;
        AddonRepository addons(account.source);
        const auto entry = [](const QString& id, const QString& manifestId, bool provided = false) {
            return QJsonObject{
                {u"id"_s, id},
                {u"manifest"_s,
                 QJsonObject{{u"id"_s, manifestId},
                             {u"name"_s, id},
                             {u"catalogs"_s,
                              QJsonArray{QJsonObject{{u"type"_s, u"movie"_s}, {u"id"_s, u"top"_s}}}}}},
                {u"position"_s, 0},
                {u"providedGlobally"_s, provided}};
        };
        const auto featured = [&](const QJsonArray& global, const QJsonArray& user) {
            account.transport->queue.push_back(
                FakeTransport::json(200, {{u"global"_s, global}, {u"user"_s, user}}));
            static_cast<void>(run<std::monostate>([&](auto reply) { addons.refresh(reply); }));
            QStringList ids;
            for (const AddonEntry& addon : addons.featured()) {
                ids.append(addon.id);
            }
            return ids;
        };
        const QString cinemeta = u"com.linvo.cinemeta"_s;
        const QJsonObject files = entry(u"files"_s, u"lms.files"_s);
        const QJsonObject copy = entry(u"copy"_s, cinemeta, true);

        // A self-hosted server lists its own files first; the carousel still
        // shows what Cinemeta ranks.
        QCOMPARE(featured({files}, {entry(u"meta"_s, cinemeta)}), QStringList{u"meta"_s});
        // The copy left out stands in only when no other is in use.
        QCOMPARE(featured({entry(u"meta"_s, cinemeta)}, {copy}), QStringList{u"meta"_s});
        QCOMPARE(featured({}, {files, copy}), QStringList{u"copy"_s});
        QVERIFY(featured({files}, {}).isEmpty());

        // Taken off Home, it leads nothing, and no copy takes its place.
        QCOMPARE(featured({entry(u"meta"_s, cinemeta)}, {copy}), QStringList{u"meta"_s});
        addons.setHiddenGlobalCatalogs({u"meta"_s});
        QVERIFY(browsableCatalogs(addons.featured()).isEmpty());
    }

    void theAddonsForEveryoneOffHomeAreOneSyncedSetting() {
        const QJsonObject none;
        QVERIFY(hiddenGlobalCatalogs(none).isEmpty());
        const QJsonValue one = hiddenGlobalCatalogsWith(none, u"g1"_s, true);
        QCOMPARE(one, QJsonValue(QJsonArray{u"g1"_s}));

        QJsonObject settings{{u"audioLanguage"_s, u"en"_s},
                             {QString(kHiddenGlobalCatalogsKey), QJsonArray{u"g1"_s, 7, u"g2"_s}}};
        QCOMPARE(hiddenGlobalCatalogs(settings), (QSet<QString>{u"g1"_s, u"g2"_s}));
        // Twice is once, and the order already saved is kept.
        QCOMPARE(hiddenGlobalCatalogsWith(settings, u"g1"_s, true),
                 QJsonValue(QJsonArray{u"g2"_s, u"g1"_s}));
        QCOMPARE(hiddenGlobalCatalogsWith(settings, u"g2"_s, false), QJsonValue(QJsonArray{u"g1"_s}));
        // The last one back clears the key.
        settings.insert(kHiddenGlobalCatalogsKey, QJsonArray{u"g1"_s});
        QVERIFY(hiddenGlobalCatalogsWith(settings, u"g1"_s, false).isNull());
    }

    void theViewerTurnsAddonsOffButNotTheOnesHaloNeeds() {
        Account account;
        AddonRepository addons(account.source);
        const auto entry = [](const QString& id, const QString& manifestId) {
            return QJsonObject{{u"id"_s, id},
                               {u"manifest"_s, QJsonObject{{u"id"_s, manifestId}, {u"name"_s, id}}},
                               {u"position"_s, 0}};
        };
        account.transport->queue.push_back(FakeTransport::json(
            200, {{u"global"_s, QJsonArray{entry(u"g1"_s, u"m.g1"_s), entry(u"meta"_s, u"com.linvo.cinemeta"_s)}},
                  {u"user"_s, QJsonArray{entry(u"u1"_s, u"m.u1"_s),
                                         entry(u"subs"_s, u"org.stremio.opensubtitlesv3"_s)}}}));
        QVERIFY(run<std::monostate>([&](auto reply) { addons.refresh(reply); }).has_value());

        QSignalSpy changed(&addons, &AddonRepository::changed);
        addons.setTurnedOff({u"g1"_s, u"u1"_s, u"meta"_s, u"subs"_s});
        QCOMPARE(changed.size(), 1);
        QStringList ids;
        for (const AddonEntry& addon : addons.effective()) {
            ids.append(addon.id);
        }
        QCOMPARE(ids, (QStringList{u"meta"_s, u"subs"_s}));
        // Still listed for the switch to turn them back on.
        QCOMPARE(addons.addons().global.size(), 2);
        addons.reset();
        QVERIFY(addons.turnedOff().isEmpty());
    }

    void theTurnedOffAddonsAreOneSyncedSetting() {
        using halo::core::addons::disabledAddonIds;
        using halo::core::addons::disabledAddonsWith;
        using halo::core::addons::isTurnedOff;
        using halo::core::addons::kDisabledAddonsKey;
        const QJsonObject none;
        QCOMPARE(disabledAddonsWith(none, u"a"_s, true), QJsonValue(QJsonArray{u"a"_s}));
        QJsonObject settings{{QString(kDisabledAddonsKey), QJsonArray{u"a"_s, 3, u"b"_s}}};
        QCOMPARE(disabledAddonIds(settings), (QSet<QString>{u"a"_s, u"b"_s}));
        QCOMPARE(disabledAddonsWith(settings, u"a"_s, true), QJsonValue(QJsonArray{u"b"_s, u"a"_s}));
        settings.insert(kDisabledAddonsKey, QJsonArray{u"a"_s});
        QVERIFY(disabledAddonsWith(settings, u"a"_s, false).isNull());
        // At most as many as the server accepts, the newest kept.
        QJsonObject many;
        for (int i = 0; i < 205; ++i) {
            many.insert(kDisabledAddonsKey, disabledAddonsWith(many, u"a%1"_s.arg(i), true));
        }
        const QSet<QString> kept = disabledAddonIds(many);
        QCOMPARE(kept.size(), 200);
        QVERIFY(kept.contains(u"a204"_s) && !kept.contains(u"a0"_s));
        const QJsonObject cinemeta{{u"id"_s, u"com.linvo.cinemeta"_s}};
        QVERIFY(!isTurnedOff(u"x"_s, cinemeta, {u"x"_s}));
        QVERIFY(isTurnedOff(u"x"_s, QJsonObject{{u"id"_s, u"other"_s}}, {u"x"_s}));
    }

    void aReportedListFromBeforeAChangeOfAccountIsNotAdopted() {
        Account account;
        WatchStateRepository states(account.source);
        const quint64 askedAt = states.generation();
        states.adopt({row(u"a"_s, 5, 200)}, askedAt);
        QCOMPARE(videos(states.all()), QStringList{u"a"_s});
        states.reset();
        states.adopt({row(u"b"_s, 5, 200)}, askedAt);
        QVERIFY(states.all().isEmpty());
        QVERIFY(!states.loaded());
        states.adopt({row(u"c"_s, 5, 200)}, states.generation());
        QCOMPARE(videos(states.all()), QStringList{u"c"_s});
    }

    void progressNotSentYetShowsOverTheServersOlderRow() {
        // Played offline: the server still has 5 s, this device 40 s.
        const QList<WatchState> server{row(u"a"_s, 5, 100), row(u"b"_s, 9, 300)};
        const QList<WatchState> pending{row(u"a"_s, 40, 200), row(u"b"_s, 1, 250),
                                        row(u"c"_s, 7, 150)};
        const QList<WatchState> view = WatchStateRepository::withPending(server, pending);
        // The server's order kept, the newer row for each video, new videos after.
        QCOMPARE(videos(view), (QStringList{u"a"_s, u"b"_s, u"c"_s}));
        QCOMPARE(view.at(0).positionSec, 40.0);
        QCOMPARE(view.at(1).positionSec, 9.0);
        QCOMPARE(view.at(2).positionSec, 7.0);
    }

    void theListShowsPendingProgressAfterEachAnswerAndWhenAsked() {
        Account account;
        QList<WatchState> pending;
        WatchStateRepository states(account.source, [&pending] { return pending; });
        // The server's answer, with this device's newer place laid over it.
        pending = {row(u"a"_s, 40, 200)};
        states.adopt({row(u"a"_s, 5, 100)}, states.generation());
        QCOMPARE(states.forVideo(u"a"_s)->positionSec, 40.0);
        // Progress staged later shows when asked, and announces it.
        QSignalSpy changed(&states, &WatchStateRepository::changed);
        pending = {row(u"a"_s, 55, 300)};
        states.showPending();
        QCOMPARE(states.forVideo(u"a"_s)->positionSec, 55.0);
        QCOMPARE(changed.count(), 1);
        // Asked again with nothing new: no change, no signal.
        states.showPending();
        QCOMPARE(changed.count(), 1);
        // Sent and settled: the server's newer answer stands alone.
        pending.clear();
        states.adopt({row(u"a"_s, 55, 300)}, states.generation());
        QCOMPARE(states.forVideo(u"a"_s)->positionSec, 55.0);
    }

    void watchStatesAreReadAndLookedUpByVideo() {
        Account account;
        WatchStateRepository states(account.source);
        account.transport->queue.push_back(FakeTransport::text(
            200, QJsonDocument(QJsonArray{QJsonObject{{u"videoId"_s, u"tt1"_s},
                                                      {u"itemId"_s, u"movie:tt1"_s},
                                                      {u"positionSec"_s, 12.5},
                                                      {u"durationSec"_s, 100},
                                                      {u"watched"_s, false},
                                                      {u"updatedAt"_s, 1}}})
                     .toJson()));
        QVERIFY(run<std::monostate>([&](auto reply) { states.refresh(reply); }).has_value());
        QCOMPARE(states.forVideo(u"tt1"_s)->positionSec, 12.5);
        QVERIFY(!states.forVideo(u"tt2"_s).has_value());
    }
};

QTEST_GUILESS_MAIN(SyncTest)
#include "tst_sync.moc"
