#pragma once

#include "downloads/DataProtector.h"
#include "secrets/SecretStore.h"

#include <memory>

namespace halo::platform {

/// Keeps each sealed request in a credential store (the Secret Service on
/// Linux) and writes only a random name for it: no cipher of its own and no
/// new dependency. The store's calls are asynchronous; these wait for them on
/// the calling thread (the download engine's), with a time limit.
///
/// Without a credential service the store keeps secrets in memory: downloads
/// still run, but a request does not survive a restart, so an interrupted
/// download has to be started again. That is logged once.
///
/// Used from one thread at a time (the engine's).
class KeyringProtector final : public core::downloads::DataProtector {
public:
    /// `store` is used only from the thread that calls this object.
    explicit KeyringProtector(std::unique_ptr<core::SecretStore> store,
                              int timeoutMilliseconds = 10'000);

    [[nodiscard]] std::optional<QByteArray> protect(QByteArrayView plain) const override;
    [[nodiscard]] std::optional<QByteArray> unprotect(QByteArrayView sealed) const override;
    void forget(QByteArrayView sealed) const override;

    /// The prefix of what `protect` returns: the format and its version.
    static constexpr QByteArrayView kPrefix = "halo-keyring-v1:";

private:
    /// The store's key for a sealed value, or empty when it is not one of ours.
    [[nodiscard]] static QString keyOf(QByteArrayView sealed);
    void noteIfNotPersistent() const;

    std::unique_ptr<core::SecretStore> store_;
    int timeoutMilliseconds_;
    mutable bool warned_ = false;
};

}  // namespace halo::platform
