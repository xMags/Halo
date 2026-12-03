#pragma once

#include <QString>

#include <expected>

namespace halo::core {

/// Why an operation failed, as far as the caller needs to tell cases apart.
enum class ErrorKind {
    /// The request never got an answer: no connection, DNS, timeout, TLS.
    Network,
    /// The server refused the credentials, after any refresh was tried.
    Unauthorized,
    /// The server answered with a failure status.
    ServerStatus,
    /// The answer arrived but was not what the contract promises.
    InvalidResponse,
    /// The operation was called off; nothing is wrong.
    Cancelled,
    /// Reading or writing local data failed.
    Storage,
    /// The server or platform does not offer this.
    Unsupported,
};

/// A failure from below the user interface. `message` is for the log, in
/// English, and is never shown to the user: view models choose that wording
/// from `kind`.
struct Error {
    ErrorKind kind;
    QString message;
    /// The HTTP status behind a `ServerStatus` or `Unauthorized` error; 0
    /// when there was none.
    int status = 0;

    friend bool operator==(const Error&, const Error&) = default;
};

/// The return type of every fallible operation below the user interface.
template <typename T>
using Result = std::expected<T, Error>;

/// The kind's name, for log lines.
[[nodiscard]] QStringView errorKindName(ErrorKind kind) noexcept;

/// One line for the log: the kind and the message.
[[nodiscard]] QString describe(const Error& error);

}  // namespace halo::core
