#pragma once

#include <QString>

#include <expected>

namespace halo::core {

/// What is wrong with a server address.
enum class AddressProblem {
    /// Nothing was given.
    Empty,
    /// It does not parse as an address.
    NotAddress,
    /// Neither https, nor http to a server on this machine.
    NotHttps,
    /// It carries credentials, a query or a fragment.
    ExtraParts,
};

/// The address of the server this build signs in to, as `HALO_SERVER_URL`
/// gives it: a full URL with a scheme, https unless the server is on this
/// machine, and only the address (a path is kept). Returned without a
/// trailing slash.
[[nodiscard]] std::expected<QString, AddressProblem> parseServerUrl(const QString& raw);

/// An address typed into a sign-in form, for a self-hosted server. The same
/// rules, except that a bare host gets `https://` in front.
[[nodiscard]] std::expected<QString, AddressProblem> parseServerAddress(const QString& raw);

}  // namespace halo::core
