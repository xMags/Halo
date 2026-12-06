#include "secrets/SecretStore.h"

#include <QTest>
#include <QUuid>

using halo::core::ErrorKind;
using halo::core::KeychainSecretStore;
using halo::core::MemorySecretStore;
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

}  // namespace

class SecretStoreTest : public QObject {
    Q_OBJECT

private slots:
    void memoryStoreKeepsAndForgets() {
        MemorySecretStore store;
        QVERIFY(!store.persistent());
        exercise(store, u"session"_s);
    }

    // The real credential store, under a throwaway service name that is
    // cleaned up again. Skipped where the platform has none.
    void systemStoreKeepsAndForgets() {
        KeychainSecretStore store(u"HaloPreviewTest-"_s +
                                  QUuid::createUuid().toString(QUuid::WithoutBraces));
        exercise(store, u"session"_s);
        if (!store.persistent()) {
            QSKIP("this machine has no credential service; the store fell back to memory");
        }
    }

    // One write the service refuses fails by itself: it is not reported as
    // saved, and the store keeps using the system for everything after it.
    void aRefusedWriteFailsAloneAndTheStoreStaysPersistent() {
#ifndef Q_OS_WIN
        QSKIP("the size limit that makes the service refuse a write is Windows'");
#else
        using Value = std::optional<QByteArray>;
        const QString service =
            u"HaloPreviewTest-"_s + QUuid::createUuid().toString(QUuid::WithoutBraces);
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
        KeychainSecretStore first(u"HaloPreviewTestA-"_s + suffix);
        KeychainSecretStore second(u"HaloPreviewTestB-"_s + suffix);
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
