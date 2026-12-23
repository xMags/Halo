#include "protect/KeyringProtector.h"
#include "secrets/SecretStore.h"

#include <QSet>
#include <QTest>
#include <QTimer>

#include <memory>

using halo::core::MemorySecretStore;
using halo::core::Reply;
using halo::core::SecretStore;
using halo::platform::KeyringProtector;

namespace {

/// Answers from the event loop, as the system credential store does, and
/// lets a test see what is stored.
class LaterStore final : public SecretStore {
public:
    [[nodiscard]] bool persistent() const override { return true; }
    void read(const QString& key, Reply<std::optional<QByteArray>> reply) override {
        QTimer::singleShot(0, [this, key, reply = std::move(reply)] {
            inner_.read(key, reply);
        });
    }
    void write(const QString& key, const QByteArray& value, Reply<std::monostate> reply) override {
        keys.insert(key);
        QTimer::singleShot(0, [this, key, value, reply = std::move(reply)] {
            inner_.write(key, value, reply);
        });
    }
    void remove(const QString& key, Reply<std::monostate> reply) override {
        keys.remove(key);
        QTimer::singleShot(0, [this, key, reply = std::move(reply)] {
            inner_.remove(key, reply);
        });
    }

    QSet<QString> keys;

private:
    MemorySecretStore inner_;
};

/// Never answers: the protector must give up rather than hang.
class SilentStore final : public SecretStore {
public:
    [[nodiscard]] bool persistent() const override { return true; }
    void read(const QString&, Reply<std::optional<QByteArray>>) override {}
    void write(const QString&, const QByteArray&, Reply<std::monostate>) override {}
    void remove(const QString&, Reply<std::monostate>) override {}
};

}  // namespace

class KeyringProtectorTest : public QObject {
    Q_OBJECT

private slots:
    void aSealedRequestNamesTheSecretAndReadsBack() {
        auto store = std::make_unique<LaterStore>();
        LaterStore* const seen = store.get();
        const KeyringProtector protector(std::move(store));
        const QByteArray plain = R"({"url":"https://cdn.test/v.mkv?key=secret"})";
        const auto sealed = protector.protect(plain);
        QVERIFY(sealed.has_value());
        QVERIFY(sealed->startsWith(KeyringProtector::kPrefix));
        // The vault file never holds the request, only the name of the secret.
        QVERIFY(!sealed->contains("secret"));
        QCOMPARE(seen->keys.size(), 1);
        QCOMPARE(protector.unprotect(*sealed), std::optional<QByteArray>(plain));
    }

    void everySealIsANewName() {
        const KeyringProtector protector(std::make_unique<MemorySecretStore>());
        const auto first = protector.protect("a");
        const auto second = protector.protect("a");
        QVERIFY(first.has_value() && second.has_value());
        QVERIFY(*first != *second);
    }

    void bytesItDidNotSealAreRefused() {
        const KeyringProtector protector(std::make_unique<MemorySecretStore>());
        QCOMPARE(protector.unprotect("DPAPI bytes from another machine"), std::nullopt);
        QCOMPARE(protector.unprotect(KeyringProtector::kPrefix.toByteArray() + "../../etc"),
                 std::nullopt);
        QCOMPARE(protector.unprotect(KeyringProtector::kPrefix.toByteArray() +
                                     QByteArray(32, 'a')),
                 std::nullopt);
        QCOMPARE(protector.unprotect({}), std::nullopt);
    }

    void aForgottenRequestIsGone() {
        auto store = std::make_unique<LaterStore>();
        LaterStore* const seen = store.get();
        const KeyringProtector protector(std::move(store));
        const auto sealed = protector.protect("request");
        QVERIFY(sealed.has_value());
        protector.forget(*sealed);
        QVERIFY(seen->keys.isEmpty());
        QCOMPARE(protector.unprotect(*sealed), std::nullopt);
        // Forgetting what is not ours, or twice, does nothing.
        protector.forget("not ours");
        protector.forget(*sealed);
    }

    void aStoreThatNeverAnswersFailsInsteadOfHanging() {
        const KeyringProtector protector(std::make_unique<SilentStore>(), 50);
        QCOMPARE(protector.protect("request"), std::nullopt);
        QCOMPARE(protector.unprotect(KeyringProtector::kPrefix.toByteArray() +
                                     QByteArray("0123456789abcdef0123456789abcdef")),
                 std::nullopt);
    }

    // The download engine is in the middle of a call of its own: a timer or a
    // queued call running then would start another transfer inside this one.
    void nothingElseRunsOnTheCallingThreadWhileItWaits() {
        const KeyringProtector protector(std::make_unique<LaterStore>());
        bool ranMeanwhile = false;
        QTimer::singleShot(0, this, [&ranMeanwhile] { ranMeanwhile = true; });
        const auto sealed = protector.protect("request");
        QVERIFY(sealed.has_value());
        QCOMPARE(protector.unprotect(*sealed), std::optional<QByteArray>("request"));
        protector.forget(*sealed);
        QVERIFY(!ranMeanwhile);
        QTRY_VERIFY(ranMeanwhile);
    }

    void withoutAKeyringRequestsLiveInMemoryAndStillWork() {
        // A memory store is what the keychain store falls back to.
        const KeyringProtector protector(std::make_unique<MemorySecretStore>());
        const auto sealed = protector.protect("request");
        QVERIFY(sealed.has_value());
        QCOMPARE(protector.unprotect(*sealed), std::optional<QByteArray>("request"));
    }
};

QTEST_GUILESS_MAIN(KeyringProtectorTest)
#include "tst_keyring_protector.moc"
