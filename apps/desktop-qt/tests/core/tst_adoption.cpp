#include "downloads/Adoption.h"

#include <QTest>

using namespace halo::core::downloads;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

Record owned(const QString& jobId, const QString& account, const QString& videoId, Status status) {
    Record record;
    record.jobId = jobId;
    record.accountKey = account;
    record.media.videoId = videoId;
    record.status = status;
    return record;
}

/// Every finished record plays unless its drive is away.
QSet<QString> playableOf(const QList<Record>& records, const QSet<QString>& unreachable) {
    QSet<QString> playable;
    for (const Record& record : records) {
        if (record.status == Status::Done && !unreachable.contains(record.jobId)) {
            playable.insert(record.jobId);
        }
    }
    return playable;
}

AdoptionPlan plan(const QList<Record>& records, const QSet<QString>& unreachable = {}) {
    return planAdoption(records, u"device"_s, u"account"_s, unreachable,
                        playableOf(records, unreachable));
}

}  // namespace

/// The retired engine's adoption cases, one for one.
class AdoptionTest : public QObject {
    Q_OBJECT

private slots:
    void adoptionMovesEveryDownloadWithoutADuplicate() {
        const AdoptionPlan p = plan({
            owned(u"d1"_s, u"device"_s, u"movie:1"_s, Status::Done),
            owned(u"d2"_s, u"device"_s, u"movie:2"_s, Status::Paused),
            owned(u"a1"_s, u"account"_s, u"movie:3"_s, Status::Done),
            owned(u"o1"_s, u"other"_s, u"movie:1"_s, Status::Done),
        });
        QCOMPARE(p.rekey, (QStringList{u"d1"_s, u"d2"_s}));
        QVERIFY(p.discard.isEmpty());
    }

    void adoptionKeepsTheFinishedCopyOfADuplicate() {
        const AdoptionPlan p = plan({
            // The device finished, the account did not: the device copy wins.
            owned(u"d1"_s, u"device"_s, u"movie:1"_s, Status::Done),
            owned(u"a1"_s, u"account"_s, u"movie:1"_s, Status::Paused),
            // Both finished: the account keeps its own.
            owned(u"d2"_s, u"device"_s, u"movie:2"_s, Status::Done),
            owned(u"a2"_s, u"account"_s, u"movie:2"_s, Status::Done),
            // Neither finished: the account keeps its own.
            owned(u"d3"_s, u"device"_s, u"movie:3"_s, Status::Failed),
            owned(u"a3"_s, u"account"_s, u"movie:3"_s, Status::Queued),
        });
        QCOMPARE(p.rekey, QStringList{u"d1"_s});
        QCOMPARE(p.discard, (QStringList{u"a1"_s, u"d2"_s, u"d3"_s}));
    }

    void aFinishedCopyWhoseFileIsGoneRanksAsUnfinished() {
        const QList<Record> records{
            owned(u"d1"_s, u"device"_s, u"movie:1"_s, Status::Done),
            owned(u"a1"_s, u"account"_s, u"movie:1"_s, Status::Done),
        };
        // The account's file was deleted by hand: the device's copy that plays wins.
        const AdoptionPlan p =
            planAdoption(records, u"device"_s, u"account"_s, {}, QSet<QString>{u"d1"_s});
        QCOMPARE(p.rekey, QStringList{u"d1"_s});
        QCOMPARE(p.discard, QStringList{u"a1"_s});
    }

    void adoptionDiscardsALosingDownloadsBackupWithIt() {
        Record replacing = owned(u"d1"_s, u"device"_s, u"movie:1"_s, Status::Paused);
        Record backup = owned(u"d0"_s, u"device"_s, u"movie:1"_s, Status::Done);
        backup.replacedBy = replacing.jobId;
        const AdoptionPlan p =
            plan({replacing, backup, owned(u"a1"_s, u"account"_s, u"movie:1"_s, Status::Done)});
        QVERIFY(p.rekey.isEmpty());
        QCOMPARE(p.discard, (QStringList{u"d0"_s, u"d1"_s}));
    }

    void adoptionNeverDeletesACopyOnADriveItCannotReach() {
        const AdoptionPlan p = plan(
            {
                // The account's finished copy is away: the device's plays, so
                // it wins, and the other is forgotten.
                owned(u"d1"_s, u"device"_s, u"movie:1"_s, Status::Done),
                owned(u"a1"_s, u"account"_s, u"movie:1"_s, Status::Done),
                // The device's copy is the one away: the account keeps its own.
                owned(u"d2"_s, u"device"_s, u"movie:2"_s, Status::Done),
                owned(u"a2"_s, u"account"_s, u"movie:2"_s, Status::Done),
            },
            {u"a1"_s, u"d2"_s});
        QCOMPARE(p.rekey, QStringList{u"d1"_s});
        QVERIFY(p.discard.isEmpty());
        QCOMPARE(p.forget, (QStringList{u"a1"_s, u"d2"_s}));
    }

    void aFinishedCopyOnADriveThatIsAwayStillBeatsAnUnfinishedOne() {
        const AdoptionPlan p = plan(
            {
                owned(u"d1"_s, u"device"_s, u"movie:1"_s, Status::Done),
                owned(u"a1"_s, u"account"_s, u"movie:1"_s, Status::Failed),
                owned(u"d2"_s, u"device"_s, u"movie:2"_s, Status::Paused),
                owned(u"a2"_s, u"account"_s, u"movie:2"_s, Status::Done),
                owned(u"d3"_s, u"device"_s, u"movie:3"_s, Status::Done),
                owned(u"a3"_s, u"account"_s, u"movie:3"_s, Status::Done),
            },
            {u"d1"_s, u"a2"_s, u"d3"_s, u"a3"_s});
        QCOMPARE(p.rekey, QStringList{u"d1"_s});
        QCOMPARE(p.discard, (QStringList{u"a1"_s, u"d2"_s}));
        QCOMPARE(p.forget, QStringList{u"d3"_s});
    }

    void aReDownloadInProgressRanksAsItsFinishedBackup() {
        Record replacing = owned(u"a1"_s, u"account"_s, u"movie:1"_s, Status::Paused);
        Record backup = owned(u"a0"_s, u"account"_s, u"movie:1"_s, Status::Done);
        backup.replacedBy = replacing.jobId;
        const AdoptionPlan p = plan(
            {replacing, backup, owned(u"d1"_s, u"device"_s, u"movie:1"_s, Status::Done)},
            {u"d1"_s});
        QVERIFY(p.rekey.isEmpty());
        QVERIFY(p.discard.isEmpty());
        QCOMPARE(p.forget, QStringList{u"d1"_s});
    }

    void aCopyThatPlaysNowBeatsAReDownloadBackedByAFinishedOne() {
        Record replacing = owned(u"a1"_s, u"account"_s, u"movie:1"_s, Status::Paused);
        Record backup = owned(u"a0"_s, u"account"_s, u"movie:1"_s, Status::Done);
        backup.replacedBy = replacing.jobId;
        const AdoptionPlan p =
            plan({replacing, backup, owned(u"d1"_s, u"device"_s, u"movie:1"_s, Status::Done)});
        QCOMPARE(p.rekey, QStringList{u"d1"_s});
        QCOMPARE(p.discard, (QStringList{u"a0"_s, u"a1"_s}));
        QVERIFY(p.forget.isEmpty());
    }

    void adoptingIntoTheSamePartitionChangesNothing() {
        const AdoptionPlan p = planAdoption(
            {owned(u"d1"_s, u"device"_s, u"movie:1"_s, Status::Done)}, u"device"_s, u"device"_s,
            {}, {u"d1"_s});
        QVERIFY(p.rekey.isEmpty() && p.discard.isEmpty() && p.forget.isEmpty());
    }
};

QTEST_GUILESS_MAIN(AdoptionTest)
#include "tst_adoption.moc"
