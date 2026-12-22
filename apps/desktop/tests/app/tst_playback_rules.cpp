#include "PlaybackRulesRig.h"
#include "models/AllowanceModel.h"
#include "models/PlaybackGate.h"
#include "models/SourcesModel.h"

#include <QSignalSpy>
#include <QTest>

using halo::app::AllowanceModel;
using halo::app::PlaybackGate;
using halo::app::SourcesModel;
using halo::core::PlaybackNotice;
using halo::testing::allowanceUrl;
using halo::testing::elsewhere;
using halo::testing::kLink;
using halo::testing::kPlayLinks;
using halo::testing::kServer;
using halo::testing::playbackUrl;
using halo::testing::Rig;
using halo::testing::streamsUrl;
using halo::testing::usedUp;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

QJsonObject meter(int remaining) {
    return {{u"text"_s, u"%1 left"_s.arg(remaining)},
            {u"detail"_s, u"3 again at midnight"_s},
            {u"segments"_s, 3},
            {u"remaining"_s, remaining},
            {u"tone"_s, remaining == 0 ? u"empty"_s : u"normal"_s}};
}

QJsonObject oneStream() {
    return {
        {u"results"_s,
         QJsonArray{QJsonObject{
             {u"addon"_s, QJsonObject{{u"id"_s, u"g1"_s}, {u"name"_s, u"Server"_s}}},
             {u"streams"_s, QJsonArray{QJsonObject{{u"url"_s, kLink}, {u"name"_s, u"1080p"_s}}}}}}},
        {u"errors"_s, QJsonArray()}};
}

}  // namespace

class PlaybackRulesTest : public QObject {
    Q_OBJECT

private slots:
    void aServerWithoutRulesIsNeverAsked() {
        Rig rig(false);
        QVERIFY(rig.ready());
        AllowanceModel allowance(rig.data);
        allowance.load(u"tt1"_s);
        PlaybackGate gate(rig.data, [] { return PlaybackGate::Moment{}; });
        bool allowed = false;
        gate.enter(kLink, {}, [&](const auto& notice) { allowed = !notice.has_value(); });
        QVERIFY(allowed);
        gate.leave();
        QTest::qWait(30);
        QVERIFY(allowance.meter().isEmpty());
        QCOMPARE(rig.transport->callsTo(kServer + u"/allowance"_s), 0);
        QCOMPARE(rig.reports().size(), 0);
    }

    void theCounterIsShownAsTheServerWordsIt() {
        Rig rig;
        rig.transport->json(allowanceUrl({}), {{u"meter"_s, meter(2)},
                                               {u"notice"_s, QJsonValue::Null},
                                               {u"refreshAt"_s, 4102444800000.0}});
        // Asked for before the server said it has rules: asked once it did.
        AllowanceModel allowance(rig.data);
        allowance.load();
        QTRY_COMPARE(allowance.meter().value(u"text"_s).toString(), u"2 left"_s);
        QCOMPARE(allowance.meter().value(u"segments"_s).toInt(), 3);
        rig.manager.signOut();
        QTRY_VERIFY(allowance.meter().isEmpty());
    }

    void aUsedUpPlanBlocksTheVideo() {
        Rig rig;
        QVERIFY(rig.ready());
        rig.transport->json(allowanceUrl(u"tt1"_s),
                            {{u"meter"_s, meter(0)}, {u"notice"_s, usedUp()}});
        rig.transport->json(streamsUrl(u"tt1"_s),
                            {{u"error"_s, u"All used."_s},
                             {u"code"_s, u"plan_limit_reached"_s},
                             {u"notice"_s, usedUp()}},
                            403);
        SourcesModel sources(rig.data, rig.prefs);
        sources.load({{u"type"_s, u"movie"_s},
                      {u"videoId"_s, u"tt1"_s},
                      {u"title"_s, u"A"_s},
                      {u"poster"_s, u"p"_s}});
        QTRY_VERIFY(sources.blocked());
        QVERIFY(!sources.unreachable());
        QCOMPARE(sources.notice().value(u"label"_s).toString(), u"Back at midnight"_s);
        QVERIFY(sources.banner().isEmpty());
        QTest::qWait(50);
        // The two answers agree, so nothing is looked up a second time.
        QCOMPARE(rig.transport->callsTo(kServer + u"/streams"_s), 1);
    }

    void sourcesAreLookedUpAgainOnceTheyMayPlay() {
        Rig rig;
        QVERIFY(rig.ready());
        rig.transport->json(allowanceUrl(u"tt1"_s),
                            {{u"meter"_s, meter(0)}, {u"notice"_s, usedUp()}});
        rig.transport->json(streamsUrl(u"tt1"_s), {{u"notice"_s, usedUp()}}, 403);
        SourcesModel sources(rig.data, rig.prefs);
        sources.load({{u"type"_s, u"movie"_s}, {u"videoId"_s, u"tt1"_s}});
        QTRY_VERIFY(sources.blocked());
        QTRY_VERIFY(!sources.allowance()->meter().isEmpty());

        rig.transport->json(allowanceUrl(u"tt1"_s),
                            {{u"meter"_s, meter(3)}, {u"notice"_s, QJsonValue::Null}});
        rig.transport->json(streamsUrl(u"tt1"_s), oneStream());
        sources.allowance()->refresh();
        QTRY_COMPARE(sources.entries().size(), 1);
        QVERIFY(!sources.blocked());
        QVERIFY(sources.notice().isEmpty());
    }

    void onlyTheServersOwnLinksAreAskedAbout() {
        Rig rig;
        QVERIFY(rig.ready());
        PlaybackGate gate(rig.data, [] { return PlaybackGate::Moment{}; });
        int answers = 0;
        gate.enter(u"https://cdn.test/own.mkv"_s, {}, [&](const auto&) { ++answers; });
        gate.enter(u"C:/Videos/film.mkv"_s, {}, [&](const auto&) { ++answers; });
        gate.leave();
        QCOMPARE(answers, 2);
        QCOMPARE(rig.reports().size(), 0);
    }

    void aRefusedStartSaysWhyAndHowToGoOn() {
        Rig rig;
        QVERIFY(rig.ready());
        rig.allows({{u"allowed"_s, false}, {u"notice"_s, elsewhere()}});
        PlaybackGate gate(rig.data, [] { return PlaybackGate::Moment{}; });
        std::optional<PlaybackNotice> refused;
        gate.enter(kLink, {}, [&](const auto& notice) { refused = notice; });
        QTRY_VERIFY(refused.has_value());
        // The button of an unknown kind is left out.
        QCOMPARE(refused->takeOvers.size(), 1);

        rig.allows({{u"allowed"_s, true}, {u"reportEverySeconds"_s, 20}});
        bool allowed = false;
        gate.enter(kLink, refused->takeOvers.first().screenId,
                   [&](const auto& notice) { allowed = !notice.has_value(); });
        QTRY_VERIFY(allowed);
        const QList<QJsonObject> reports = rig.reports();
        QCOMPARE(reports.size(), 2);
        QCOMPARE(reports.last().value(u"link"_s).toString(), kLink);
        QCOMPARE(reports.last().value(u"state"_s).toString(), u"start"_s);
        QCOMPARE(reports.last().value(u"takeOver"_s).toString(), u"s2"_s);
    }

    void anotherScreenTakingOverEndsThisOne() {
        Rig rig;
        QVERIFY(rig.ready());
        rig.allows({{u"allowed"_s, true}, {u"reportEverySeconds"_s, 20}});
        PlaybackGate::Moment moment{true, 1747.0};
        PlaybackGate gate(rig.data, [&moment] { return moment; });
        bool started = false;
        gate.enter(kLink, {}, [&](const auto&) { started = true; });
        QTRY_VERIFY(started);
        QSignalSpy takenOver(&gate, &PlaybackGate::takenOver);

        rig.allows({{u"allowed"_s, false}, {u"notice"_s, elsewhere()}});
        gate.report();
        QTRY_COMPARE(takenOver.size(), 1);
        QCOMPARE(rig.reports().last().value(u"state"_s).toString(), u"paused"_s);
        QCOMPARE(rig.reports().last().value(u"positionSec"_s).toDouble(), 1747.0);

        // The place is the other screen's now: nothing more is said for it.
        gate.report();
        gate.leave();
        QTest::qWait(30);
        QCOMPARE(rig.reports().size(), 2);
    }

    void leavingFreesTheScreen() {
        Rig rig;
        QVERIFY(rig.ready());
        rig.allows({{u"allowed"_s, true}, {u"reportEverySeconds"_s, 20}});
        PlaybackGate gate(rig.data, [] { return PlaybackGate::Moment{}; });
        bool started = false;
        gate.enter(kLink, {}, [&](const auto&) { started = true; });
        QTRY_VERIFY(started);
        gate.leave();
        QTRY_COMPARE(rig.reports().size(), 2);
        QCOMPARE(rig.reports().last().value(u"state"_s).toString(), u"stopped"_s);
    }

    void aServerThatDoesNotAnswerNeverStopsPlayback() {
        Rig rig;
        QVERIFY(rig.ready());
        rig.transport->json(playbackUrl(), {{u"error"_s, u"down"_s}}, 500);
        PlaybackGate gate(rig.data, [] { return PlaybackGate::Moment{}; });
        bool allowed = false;
        gate.enter(kLink, {}, [&](const auto& notice) { allowed = !notice.has_value(); });
        QTRY_VERIFY(allowed);
    }

    // A "stopped" that arrived after the next start would free the place of
    // the screen that just started.
    void whatIsSaidOfOneVideoArrivesBeforeTheNextStarts() {
        Rig rig;
        QVERIFY(rig.ready());
        const QJsonObject yes{{u"allowed"_s, true}, {u"reportEverySeconds"_s, 20}};
        rig.allows(yes);
        PlaybackGate gate(rig.data, [] { return PlaybackGate::Moment{}; });
        int starts = 0;
        const auto started = [&](const auto& notice) { starts += notice.has_value() ? 0 : 1; };
        gate.enter(kLink, {}, started);
        QTRY_COMPARE(starts, 1);

        rig.transport->hang(playbackUrl());
        gate.report();
        gate.report();
        gate.enter(kPlayLinks + u"next/Film.mkv"_s, {}, started);
        QTest::qWait(30);
        // One on its way; the rest wait for its answer.
        QCOMPARE(rig.reports().size(), 2);
        rig.transport->answerHung(yes);
        QTRY_COMPARE(rig.reports().size(), 3);
        rig.transport->answerHung(yes);
        QTRY_COMPARE(rig.reports().size(), 4);
        rig.transport->answerHung(yes);
        QTRY_COMPARE(starts, 2);

        QStringList states;
        for (const QJsonObject& report : rig.reports()) {
            states.append(report.value(u"state"_s).toString());
        }
        // The second "playing" was overtaken before it went.
        QCOMPARE(states, QStringList({u"start"_s, u"playing"_s, u"stopped"_s, u"start"_s}));
    }

    void aReportThatHangsHoldsUpTheRestOnlyForAWhile() {
        Rig rig;
        QVERIFY(rig.ready());
        rig.allows({{u"allowed"_s, true}, {u"reportEverySeconds"_s, 60}});
        PlaybackGate gate(rig.data, [] { return PlaybackGate::Moment{}; });
        bool started = false;
        gate.enter(kLink, {}, [&](const auto&) { started = true; });
        QTRY_VERIFY(started);

        rig.transport->hang(playbackUrl());
        gate.report();
        gate.leave();
        QTRY_COMPARE_WITH_TIMEOUT(rig.reports().size(), 3,
                                  PlaybackGate::kSendMilliseconds + 2000);
        QCOMPARE(rig.reports().last().value(u"state"_s).toString(), u"stopped"_s);
    }

    void aCounterThatCouldNotBeAskedForIsAskedForAgain() {
        Rig rig;
        QVERIFY(rig.ready());
        rig.transport->json(allowanceUrl({}), {{u"meter"_s, meter(0)}});
        AllowanceModel allowance(rig.data, nullptr, 100);
        allowance.load();
        QTRY_COMPARE(allowance.meter().value(u"text"_s).toString(), u"0 left"_s);

        rig.transport->json(allowanceUrl({}), {}, 500);
        allowance.refresh();
        QTest::qWait(30);
        // Still what the server last said.
        QCOMPARE(allowance.meter().value(u"text"_s).toString(), u"0 left"_s);
        rig.transport->json(allowanceUrl({}), {{u"meter"_s, meter(3)}});
        QTRY_COMPARE(allowance.meter().value(u"text"_s).toString(), u"3 left"_s);
    }
};

QTEST_GUILESS_MAIN(PlaybackRulesTest)
#include "tst_playback_rules.moc"
