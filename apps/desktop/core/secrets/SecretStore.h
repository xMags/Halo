#pragma once

#include "async/Reply.h"

#include <QByteArray>
#include <QString>

#include <functional>

namespace QKeychain {
class Job;
}
#include <map>
#include <memory>
#include <optional>
#include <variant>

namespace halo::core {

/// Keeps small secrets (a session, a refresh token) where the operating
/// system keeps credentials. Keys are short names; values are bytes.
/// Callbacks run on the calling thread from the event loop. A store is used
/// from one thread; stores on different threads may share a service.
class SecretStore {
public:
    SecretStore() = default;
    SecretStore(const SecretStore&) = delete;
    SecretStore& operator=(const SecretStore&) = delete;
    virtual ~SecretStore() = default;

    /// Whether what is stored survives a restart. False when there is no
    /// credential service: secrets then live in memory only, and the user is
    /// asked to sign in again at the next start.
    [[nodiscard]] virtual bool persistent() const = 0;

    /// The value under `key`, or nothing when there is none.
    virtual void read(const QString& key, Reply<std::optional<QByteArray>> reply) = 0;
    virtual void write(const QString& key, const QByteArray& value,
                       Reply<std::monostate> reply) = 0;
    /// Forgets `key`; forgetting what is not there succeeds.
    virtual void remove(const QString& key, Reply<std::monostate> reply) = 0;
};

/// Secrets held in memory only. The store of last resort, and the one tests
/// use. Never writes a file.
class MemorySecretStore final : public SecretStore {
public:
    [[nodiscard]] bool persistent() const override { return false; }
    void read(const QString& key, Reply<std::optional<QByteArray>> reply) override;
    void write(const QString& key, const QByteArray& value, Reply<std::monostate> reply) override;
    void remove(const QString& key, Reply<std::monostate> reply) override;

private:
    std::map<QString, QByteArray> values_;
};

/// The system credential store (Windows Credential Manager, the Secret
/// Service on Linux), under one service name. When the platform has no such
/// service (a Linux desktop without a keyring), it falls back to memory for
/// the rest of the run and says so through `persistent`; it never writes a
/// plain file. Any other failure (on Windows, a value over 2560 bytes) fails
/// that one request and changes nothing else.
class KeychainSecretStore final : public SecretStore {
public:
    /// `service` names this app's entries, such as `Halo`.
    explicit KeychainSecretStore(QString service);
    ~KeychainSecretStore() override;

    [[nodiscard]] bool persistent() const override { return !fellBack_; }
    void read(const QString& key, Reply<std::optional<QByteArray>> reply) override;
    void write(const QString& key, const QByteArray& value, Reply<std::monostate> reply) override;
    void remove(const QString& key, Reply<std::monostate> reply) override;

    /// Waits (spinning the event loop) until every request to the credential
    /// service has finished, or `milliseconds` have passed. Called as the
    /// application quits, so a session just forgotten is not left behind by
    /// a request that had not completed.
    void waitUntilIdle(int milliseconds);

private:
    /// Counts a request to the credential service as running until it ends.
    void started(QKeychain::Job& job);
    /// The name `key` is filed under: `<service>/<key>`.
    [[nodiscard]] QString entryKey(const QString& key) const;
    /// The credential service is unavailable (`job` says why): secrets stay in
    /// memory for the rest of the run, which the log says once.
    void fallBack(const QKeychain::Job& job);

    int pending_ = 0;
    QString service_;
    /// Set once the credential service proved unavailable; from then on
    /// every call is answered from `memory_`.
    bool fellBack_ = false;
    MemorySecretStore memory_;
};

}  // namespace halo::core
