#include "mpv/DecoderMemory.h"

#include <QByteArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QStringList>
#include <QTest>

#include <memory>

using halo::mpv::DecoderMemory;

namespace {

constexpr qint64 kDayMs = 24LL * 60 * 60 * 1000;
constexpr qint64 kNow = 1'800'000'000'000LL;
const QString kVersion = QStringLiteral("2.0.0");

/// A memory over a store the test can read and hand to the next run.
struct Store {
    QByteArray bytes;
    int writes = 0;

    [[nodiscard]] std::unique_ptr<DecoderMemory> open(const QString& version = kVersion) {
        return std::make_unique<DecoderMemory>(version, bytes, [this](const QByteArray& next) {
            bytes = next;
            ++writes;
        });
    }

    [[nodiscard]] QJsonObject json() const { return QJsonDocument::fromJson(bytes).object(); }
};

}  // namespace

class DecoderMemoryTest final : public QObject {
    Q_OBJECT

private slots:
    void startsWithNothingBlocked() {
        Store store;
        const auto memory = store.open();
        QVERIFY(memory->blockedCodecs(kNow).isEmpty());
        QCOMPARE(store.writes, 0);
    }

    void aFailureBlocksItsCodecAcrossRuns() {
        Store store;
        {
            const auto memory = store.open();
            QSignalSpy changed(memory.get(), &DecoderMemory::changed);
            memory->recordFailure(QStringLiteral("hevc"), kNow);
            memory->recordFailure(QStringLiteral("av1"), kNow);
            QCOMPARE(changed.count(), 2);
            QCOMPARE(memory->blockedCodecs(kNow), (QStringList{QStringLiteral("av1"), QStringLiteral("hevc")}));
        }
        const auto next = store.open();
        QCOMPARE(next->blockedCodecs(kNow + kDayMs),
                 (QStringList{QStringLiteral("av1"), QStringLiteral("hevc")}));
    }

    void anUnknownCodecBlocksEveryCodec() {
        Store store;
        const auto memory = store.open();
        memory->recordFailure(QStringLiteral("hevc"), kNow);
        memory->recordFailure(QString(), kNow);
        QCOMPARE(memory->blockedCodecs(kNow), QStringList{QString::fromLatin1(DecoderMemory::kAnyCodec)});
    }

    void failuresAreForgottenAfterTheirTerm() {
        Store store;
        const auto memory = store.open();
        memory->recordFailure(QStringLiteral("hevc"), kNow);
        const qint64 term = DecoderMemory::kForgetAfterDays * kDayMs;
        QCOMPARE(memory->blockedCodecs(kNow + term - 1), QStringList{QStringLiteral("hevc")});
        QVERIFY(memory->blockedCodecs(kNow + term).isEmpty());
    }

    void anotherVersionStartsAfresh() {
        Store store;
        store.open()->recordFailure(QStringLiteral("hevc"), kNow);
        const auto updated = store.open(QStringLiteral("2.0.1"));
        QVERIFY(updated->blockedCodecs(kNow).isEmpty());
    }

    void forgetClearsEverything() {
        Store store;
        const auto memory = store.open();
        memory->recordFailure(QStringLiteral("hevc"), kNow);
        QSignalSpy changed(memory.get(), &DecoderMemory::changed);
        memory->forget();
        QCOMPARE(changed.count(), 1);
        QVERIFY(memory->blockedCodecs(kNow).isEmpty());
        QVERIFY(store.open()->blockedCodecs(kNow).isEmpty());
        // Nothing to forget: no write, no signal.
        const int writes = store.writes;
        memory->forget();
        QCOMPARE(store.writes, writes);
        QCOMPARE(changed.count(), 1);
    }

    // The mark must be on disk before the decoder runs: every step writes.
    void anAttemptIsWrittenAtOnce() {
        Store store;
        const auto memory = store.open();
        memory->beginAttempt(QString());
        QCOMPARE(store.json().value(u"attempt").toString(), QString::fromLatin1(DecoderMemory::kAnyCodec));
        memory->noteAttemptCodec(QStringLiteral("hevc"));
        QCOMPARE(store.json().value(u"attempt").toString(), QStringLiteral("hevc"));
        memory->endAttempt();
        QVERIFY(!store.json().contains(u"attempt"));
    }

    void oneUnsurvivedAttemptIsNotEnough() {
        Store store;
        store.open()->beginAttempt(QStringLiteral("hevc"));
        // The process ended here. The next run reads the mark.
        const auto second = store.open();
        second->recoverInterrupted(kNow);
        QVERIFY(second->blockedCodecs(kNow).isEmpty());
        QVERIFY(!store.json().contains(u"attempt"));
        QCOMPARE(store.json().value(u"strikes").toObject().value(u"hevc").toInt(), 1);
    }

    void twoInARowBlockTheCodec() {
        Store store;
        store.open()->beginAttempt(QStringLiteral("hevc"));
        {
            const auto second = store.open();
            second->recoverInterrupted(kNow);
            second->beginAttempt(QStringLiteral("hevc"));
        }
        const auto third = store.open();
        QSignalSpy changed(third.get(), &DecoderMemory::changed);
        third->recoverInterrupted(kNow);
        QCOMPARE(changed.count(), 1);
        QCOMPARE(third->blockedCodecs(kNow), QStringList{QStringLiteral("hevc")});
        QVERIFY(store.json().value(u"strikes").toObject().isEmpty());
    }

    void aGoodRunBetweenClearsTheCount() {
        Store store;
        store.open()->beginAttempt(QStringLiteral("hevc"));
        {
            const auto second = store.open();
            second->recoverInterrupted(kNow);
            second->beginAttempt(QStringLiteral("hevc"));
            second->attemptSucceeded();
            second->beginAttempt(QStringLiteral("hevc"));
        }
        const auto third = store.open();
        third->recoverInterrupted(kNow);
        QVERIFY(third->blockedCodecs(kNow).isEmpty());
    }

    void strikesCountPerCodec() {
        Store store;
        store.open()->beginAttempt(QStringLiteral("hevc"));
        {
            const auto second = store.open();
            second->recoverInterrupted(kNow);
            second->beginAttempt(QStringLiteral("av1"));
        }
        const auto third = store.open();
        third->recoverInterrupted(kNow);
        QVERIFY(third->blockedCodecs(kNow).isEmpty());
    }

    void aCleanEndLeavesNothingToRecover() {
        Store store;
        {
            const auto memory = store.open();
            memory->beginAttempt(QStringLiteral("hevc"));
            memory->endAttempt();
        }
        const auto next = store.open();
        next->recoverInterrupted(kNow);
        QVERIFY(!store.json().value(u"strikes").toObject().contains(u"hevc"));
    }

    // A crash just after an update still counts: it happened on this machine.
    void anAttemptSurvivesAVersionChange() {
        Store store;
        {
            const auto memory = store.open();
            memory->recoverInterrupted(kNow);
            memory->beginAttempt(QStringLiteral("hevc"));
        }
        const auto updated = store.open(QStringLiteral("2.0.1"));
        updated->recoverInterrupted(kNow);
        QCOMPARE(store.json().value(u"strikes").toObject().value(u"hevc").toInt(), 1);
    }

    void aFailureEndsTheAttempt() {
        Store store;
        const auto memory = store.open();
        memory->beginAttempt(QStringLiteral("hevc"));
        memory->recordFailure(QStringLiteral("hevc"), kNow);
        QVERIFY(!store.json().contains(u"attempt"));
    }

    void unusableStoresAreIgnored() {
        const QList<QByteArray> stores{
            QByteArrayLiteral("not json"),
            QByteArrayLiteral("{\"format\":2,\"app\":\"2.0.0\",\"failures\":{\"hevc\":1}}"),
            QByteArrayLiteral("{\"format\":1,\"app\":\"2.0.0\",\"failures\":{\"HEVC,av1\":1800000000000,"
                              "\"vp9\":\"soon\",\"av1\":-4}}"),
        };
        for (const QByteArray& bytes : stores) {
            Store store{bytes};
            QVERIFY2(store.open()->blockedCodecs(kNow).isEmpty(), bytes.constData());
        }
    }
};

QTEST_GUILESS_MAIN(DecoderMemoryTest)
#include "tst_decoder_memory.moc"
