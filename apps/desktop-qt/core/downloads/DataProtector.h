#pragma once

#include <QByteArray>
#include <QByteArrayView>

#include <optional>

namespace halo::core::downloads {

/// Seals small secrets for this user on this machine (the request vault:
/// a download's URL and headers can carry a debrid key). On Windows it is
/// DPAPI; on Linux the secret itself is kept in the Secret Service and the
/// sealed bytes only name it. Nothing is ever written unsealed: a build
/// without a protector cannot keep a request across a restart.
class DataProtector {
public:
    DataProtector() = default;
    DataProtector(const DataProtector&) = delete;
    DataProtector& operator=(const DataProtector&) = delete;
    virtual ~DataProtector() = default;

    [[nodiscard]] virtual std::optional<QByteArray> protect(QByteArrayView plain) const = 0;
    /// Nothing when the bytes are damaged or were sealed for another user.
    [[nodiscard]] virtual std::optional<QByteArray> unprotect(QByteArrayView sealed) const = 0;
    /// The sealed bytes are about to be thrown away: a protector that keeps
    /// the secret elsewhere lets it go. Nothing to do for one that does not.
    virtual void forget(QByteArrayView sealed) const { static_cast<void>(sealed); }
};

}  // namespace halo::core::downloads
