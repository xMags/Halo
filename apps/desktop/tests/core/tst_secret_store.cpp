#include "secrets/PiecedSecretStore.h"
#include "secrets/SecretStore.h"

#include <QCryptographicHash>
#include <QTest>
#include <QThread>
#include <QUuid>

#include <memory>

using halo::core::ErrorKind;
using halo::core::KeychainSecretStore;
using halo::core::MemorySecretStore;
using halo::core::PiecedSecretStore;
using halo::core::Result;
using halo::core::SecretStore;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

template <typename T, typename Start>
Result<T> run(Start start) {
    std::optional<Result<T>> result;
    start([&result](Result<T> answer) { result.emplace(std::move(answer)); });
    if (!QTest::qWaitFor([&result] { return result.has_value(); }, 10000)) {
        return std::unexpected(halo::core::Error{ErrorKind::Storage, u"no answer"_s});
    }
    return std::move(*result);
}

/// Writes, reads, replaces and removes a value; the same for every store.
void exercise(SecretStore& store, const QString& key) {
    using Value = std::optional<QByteArray>;
    QVERIFY(!run<Value>([&](auto reply) { store.read(key, reply); }).value().has_value());

    QVERIFY(run<std::monostate>([&](auto reply) { store.write(key, "first", reply); }).has_value());
    QCOMPARE(run<Value>([&](auto reply) { store.read(key, reply); }).value(), Value("first"));

    // Binary-safe, and a write replaces.
    const QByteArray binary("a\0b\xff", 4);
    QVERIFY(run<std::monostate>([&](auto reply) { store.write(key, binary, reply); }).has_value());
    QCOMPARE(run<Value>([&](auto reply) { store.read(key, reply); }).value(), Value(binary));

    QVERIFY(run<std::monostate>([&](auto reply) { store.remove(key, reply); }).has_value());
    QVERIFY(!run<Value>([&](auto reply) { store.read(key, reply); }).value().has_value());
    // Forgetting what is not there succeeds.
    QVERIFY(run<std::monostate>([&](auto reply) { store.remove(key, reply); }).has_value());
}

/// A store whose writes fail for keys that contain `refused`.
class RefusingStore final : public SecretStore {
public:
    explicit RefusingStore(std::shared_ptr<SecretStore> inner) : inner_(std::move(inner)) {}
    QString refused;

    [[nodiscard]] bool persistent() const override { return true; }
    void read(const QString& key, halo::core::Reply<std::optional<QByteArray>> reply) override {
        inner_->read(key, std::move(reply));
    }
    void write(const QString& key, const QByteArray& value,
               halo::core::Reply<std::monostate> reply) override {
        if (!refused.isEmpty() && key.contains(refused)) {
            reply(std::unexpected(halo::core::Error{ErrorKind::Storage, u"refused"_s}));
            return;
        }
        inner_->write(key, value, std::move(reply));
    }
    void remove(const QString& key, halo::core::Reply<std::monostate> reply) override {
        inner_->remove(key, std::move(reply));
    }

private:
    std::shared_ptr<SecretStore> inner_;
};

QByteArray large(char fill, int size = 50) {
    QByteArray value(size, fill);
    value[0] = '{';
    return value;
}

/// Where the first piece of `value` is kept under `key`.
QString firstPiece(const QString& key, const QByteArray& value) {
    const QByteArray digest =
        QCryptographicHash::hash(value, QCryptographicHash::Sha256).toHex().left(16);
    return key + u'#' + QString::fromLatin1(digest) + u".0"_s;
}

}  // namespace

class SecretStoreTest : public QObject {
    Q_OBJECT

private slots:
    void memoryStoreKeepsAndForgets() {
        MemorySecretStore store;
        QVERIFY(!store.persistent());
        exercise(store, u"session"_s);
    }

    // Small values pass as they are; large ones are cut into pieces of 16.
    void piecesKeepAndForgetLikeOneEntry() {
        const auto memory = std::make_shared<MemorySecretStore>();
        PiecedSecretStore store(memory, 16);
        exercise(store, u"session"_s);

        using Value = std::optional<QByteArray>;
        const QByteArray value = large('a');
        QVERIFY(run<std::monostate>([&](auto reply) { store.write(u"session"_s, value, reply); })
                    .has_value());
        QCOMPARE(run<Value>([&](auto reply) { store.read(u"session"_s, reply); }).value(),
                 Value(value));
        // Each entry it made is within the limit.
        const Value piece =
            run<Value>([&](auto reply) { memory->read(firstPiece(u"session"_s, value), reply); })
                .value();
        QVERIFY(piece.has_value());
        QCOMPARE(piece->size(), 16);

        QVERIFY(run<std::monostate>([&](auto reply) { store.remove(u"session"_s, reply); })
                    .has_value());
        QVERIFY(!run<Value>([&](auto reply) { store.read(u"session"_s, reply); }).value());
        QVERIFY(!run<Value>([&](auto reply) {
                     memory->read(firstPiece(u"session"_s, value), reply);
                 }).value());
    }

    // A new value's pieces never overwrite the current one's, and the
    // replaced pieces go once the new header is down.
    void replacingALargeValueLeavesNoOldPieces() {
        using Value = std::optional<QByteArray>;
        const auto memory = std::make_shared<MemorySecretStore>();
        PiecedSecretStore store(memory, 16);
        const QByteArray first = large('a');
        const QByteArray second = large('b', 70);
        QVERIFY(run<std::monostate>([&](auto reply) { store.write(u"s"_s, first, reply); })
                    .has_value());
        QVERIFY(run<std::monostate>([&](auto reply) { store.write(u"s"_s, second, reply); })
                    .has_value());
        QCOMPARE(run<Value>([&](auto reply) { store.read(u"s"_s, reply); }).value(), Value(second));
        QVERIFY(!run<Value>([&](auto reply) { memory->read(firstPiece(u"s"_s, first), reply); })
                     .value());
        // Back to a small value: no pieces at all.
        QVERIFY(run<std::monostate>([&](auto reply) { store.write(u"s"_s, "small", reply); })
                    .has_value());
        QVERIFY(!run<Value>([&](auto reply) { memory->read(firstPiece(u"s"_s, second), reply); })
                     .value());
    }

    // A write that fails part-way keeps the value it was replacing.
    void anInterruptedWriteKeepsTheValueBefore() {
        using Value = std::optional<QByteArray>;
        const auto refusing = std::make_shared<RefusingStore>(std::make_shared<MemorySecretStore>());
        PiecedSecretStore store(refusing, 16);
        const QByteArray first = large('a');
        QVERIFY(run<std::monostate>([&](auto reply) { store.write(u"s"_s, first, reply); })
                    .has_value());
        refusing->refused = u".2"_s;
        QVERIFY(!run<std::monostate>([&](auto reply) { store.write(u"s"_s, large('b'), reply); })
                     .has_value());
        QCOMPARE(run<Value>([&](auto reply) { store.read(u"s"_s, reply); }).value(), Value(first));
    }

    // A removal asked for while a write is still under way (sign-out during a
    // token refresh) wins: the value does not come back, and no piece is left.
    void aRemovalAfterAWriteInFlightLeavesNothing() {
        using Value = std::optional<QByteArray>;
        const auto memory = std::make_shared<MemorySecretStore>();
        PiecedSecretStore store(memory, 16);
        const QByteArray value = large('a');
        std::optional<Result<std::monostate>> written;
        store.write(u"s"_s, value, [&written](auto answer) { written = answer; });
        QVERIFY(!written.has_value());
        QVERIFY(run<std::monostate>([&](auto reply) { store.remove(u"s"_s, reply); }).has_value());
        QVERIFY(written.has_value() && written->has_value());
        QVERIFY(!run<Value>([&](auto reply) { store.read(u"s"_s, reply); }).value());
        QVERIFY(!run<Value>([&](auto reply) { memory->read(u"s"_s, reply); }).value());
        QVERIFY(!run<Value>([&](auto reply) { memory->read(firstPiece(u"s"_s, value), reply); })
                     .value());
    }

    // Two writes in flight at once end with the later value, and only its pieces.
    void overlappingWritesKeepTheLaterValue() {
        using Value = std::optional<QByteArray>;
        const auto memory = std::make_shared<MemorySecretStore>();
        PiecedSecretStore store(memory, 16);
        const QByteArray older = large('a', 80);
        const QByteArray newer = large('b', 40);
        store.write(u"s"_s, older, [](auto) {});
        QVERIFY(run<std::monostate>([&](auto reply) { store.write(u"s"_s, newer, reply); })
                    .has_value());
        QCOMPARE(run<Value>([&](auto reply) { store.read(u"s"_s, reply); }).value(), Value(newer));
        QVERIFY(!run<Value>([&](auto reply) { memory->read(firstPiece(u"s"_s, older), reply); })
                     .value());
    }

    // Pieces that do not add up are an error, never another value.
    void aDamagedPieceIsAnError() {
        using Value = std::optional<QByteArray>;
        const auto memory = std::make_shared<MemorySecretStore>();
        PiecedSecretStore store(memory, 16);
        const QByteArray value = large('a');
        QVERIFY(run<std::monostate>([&](auto reply) { store.write(u"s"_s, value, reply); })
                    .has_value());
        QVERIFY(run<std::monostate>([&](auto reply) {
                    memory->write(firstPiece(u"s"_s, value), QByteArray(16, 'z'), reply);
                }).has_value());
        const auto read = run<Value>([&](auto reply) { store.read(u"s"_s, reply); });
        QVERIFY(!read.has_value());
        QCOMPARE(read.error().kind, ErrorKind::Storage);
    }

    // A value well over Windows' 2560-byte limit reaches the real store.
    void theSystemStoreKeepsAValueLargerThanOneEntry() {
        using Value = std::optional<QByteArray>;
        const QString service =
            u"HaloTest-"_s + QUuid::createUuid().toString(QUuid::WithoutBraces);
        const auto system = std::make_shared<KeychainSecretStore>(service);
        PiecedSecretStore store(system);
        const QByteArray value = large('x', 6000);
        const auto written =
            run<std::monostate>([&](auto reply) { store.write(u"session"_s, value, reply); });
        PiecedSecretStore reopened(std::make_shared<KeychainSecretStore>(service));
        const auto read = run<Value>([&](auto reply) { reopened.read(u"session"_s, reply); });
        QVERIFY(run<std::monostate>([&](auto reply) { store.remove(u"session"_s, reply); })
                    .has_value());
        if (!system->persistent()) {
            QSKIP("this machine has no credential service; the store fell back to memory");
        }
        QVERIFY(written.has_value());
        QCOMPARE(read.value(), Value(value));
    }

    // The real credential store, under a throwaway service name that is
    // cleaned up again. Skipped where the platform has none.
    void systemStoreKeepsAndForgets() {
        KeychainSecretStore store(u"HaloTest-"_s +
                                  QUuid::createUuid().toString(QUuid::WithoutBraces));
        exercise(store, u"session"_s);
        if (!store.persistent()) {
            QSKIP("this machine has no credential service; the store fell back to memory");
        }
    }

    // On Linux the downloads' requests are kept there from a thread of their
    // own, and the GUI thread, which asked before it, may be waiting for the
    // download engine: those requests are answered all the same.
    void aThreadIsAnsweredWhileAnotherThatAskedWaits() {
        constexpr int kRequests = 3;
        const QString service =
            u"HaloTest-"_s + QUuid::createUuid().toString(QUuid::WithoutBraces);
        // Forgetting always reaches the service, also where it is missing.
        const auto forget = [](KeychainSecretStore& store) {
            return run<std::monostate>([&store](auto reply) { store.remove(u"session"_s, reply); })
                .has_value();
        };
        KeychainSecretStore here(service);
        QVERIFY(forget(here));

        int answered = 0;
        const std::unique_ptr<QThread> elsewhere(QThread::create([&service, &forget, &answered] {
            KeychainSecretStore store(service);
            while (answered < kRequests && forget(store)) {
                ++answered;
            }
        }));
        elsewhere->start();

        QVERIFY(elsewhere->wait(20000));
        QCOMPARE(answered, kRequests);
    }

    // One write the service refuses fails by itself: it is not reported as
    // saved, and the store keeps using the system for everything after it.
    void aRefusedWriteFailsAloneAndTheStoreStaysPersistent() {
#ifndef Q_OS_WIN
        QSKIP("the size limit that makes the service refuse a write is Windows'");
#else
        using Value = std::optional<QByteArray>;
        const QString service =
            u"HaloTest-"_s + QUuid::createUuid().toString(QUuid::WithoutBraces);
        KeychainSecretStore store(service);
        const QString key = u"session"_s;
        const QByteArray tooLarge(4096, 'x');
        const auto refused =
            run<std::monostate>([&](auto reply) { store.write(key, tooLarge, reply); });
        QVERIFY(!refused.has_value());
        QVERIFY(store.persistent());
        QVERIFY(
            run<std::monostate>([&](auto reply) { store.write(key, "small", reply); }).has_value());
        // Another store over the same service reads it: it reached the system.
        KeychainSecretStore reopened(service);
        const Result<Value> read = run<Value>([&](auto reply) { reopened.read(key, reply); });
        QVERIFY(run<std::monostate>([&](auto reply) { store.remove(key, reply); }).has_value());
        QCOMPARE(read.value(), Value("small"));
#endif
    }

    // Two service names keep two entries under the same key: a check run's
    // session never becomes the person's own.
    void twoServicesNeverShareAnEntry() {
        using Value = std::optional<QByteArray>;
        const QString suffix = QUuid::createUuid().toString(QUuid::WithoutBraces);
        KeychainSecretStore first(u"HaloTestA-"_s + suffix);
        KeychainSecretStore second(u"HaloTestB-"_s + suffix);
        const QString key = u"session"_s;
        QVERIFY(
            run<std::monostate>([&](auto reply) { first.write(key, "mine", reply); }).has_value());
        const Result<Value> other = run<Value>([&](auto reply) { second.read(key, reply); });
        QVERIFY(run<std::monostate>([&](auto reply) { first.remove(key, reply); }).has_value());
        if (!first.persistent()) {
            QSKIP("this machine has no credential service; the store fell back to memory");
        }
        QVERIFY(other.has_value());
        QVERIFY(!other->has_value());
    }
};

QTEST_GUILESS_MAIN(SecretStoreTest)
#include "tst_secret_store.moc"
