#pragma once

#include "downloads/DataProtector.h"
#include "secrets/SecretStore.h"

#include <QObject>
#include <QThread>

#include <functional>
#include <memory>

namespace halo::platform {

/// Keeps each sealed request in a credential store (the Secret Service on
/// Linux) and writes only a random name for it: no cipher of its own and no
/// new dependency. The store works on a thread of this object's own, and each
/// call here blocks until it has answered, with a time limit. Nothing else runs
/// on the calling thread meanwhile: the download engine would otherwise start
/// or remove a transfer in the middle of another call.
///
/// Without a credential service the store keeps secrets in memory: downloads
/// still run, but a request does not survive a restart, so an interrupted
/// download has to be started again. That is logged once.
///
/// Used from one thread at a time (the engine's).
class KeyringProtector final : public core::downloads::DataProtector {
public:
    explicit KeyringProtector(std::unique_ptr<core::SecretStore> store,
                              int timeoutMilliseconds = 10'000);
    ~KeyringProtector() override;

    [[nodiscard]] std::optional<QByteArray> protect(QByteArrayView plain) const override;
    [[nodiscard]] std::optional<QByteArray> unprotect(QByteArrayView sealed) const override;
    void forget(QByteArrayView sealed) const override;

    /// The prefix of what `protect` returns: the format and its version.
    static constexpr QByteArrayView kPrefix = "halo-keyring-v1:";

private:
    /// The store's key for a sealed value, or empty when it is not one of ours.
    [[nodiscard]] static QString keyOf(QByteArrayView sealed);
    /// Runs one store call on the store's thread and blocks until its answer.
    /// Nothing when none came in time.
    template <typename T>
    std::optional<core::Result<T>> ask(
        std::function<void(core::SecretStore&, core::Reply<T>)> start) const;
    void noteNotPersistent() const;

    /// Used on `thread_` only.
    std::unique_ptr<core::SecretStore> store_;
    QThread thread_;
    /// Lives on `thread_`; it is where calls to the store are delivered.
    mutable QObject anchor_;
    int timeoutMilliseconds_;
    mutable bool warned_ = false;
};

}  // namespace halo::platform
