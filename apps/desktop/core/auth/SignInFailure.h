#pragma once

#include <QString>

#include <expected>
#include <functional>
#include <map>

namespace halo::core {

/// How a failed sign-in reads on the sign-in page: the person backed out,
/// the provider declined, the request expired, the provider answered and
/// said no, or Halo could not be reached.
enum class SignInFailureKind {
    Cancelled,
    Declined,
    Expired,
    /// The provider answered with a reason (a disabled account, a bad
    /// request); `message` carries it for the page to show.
    Refused,
    /// Anything else. `message` is the technical detail, for the log.
    Unreachable,
};

struct SignInFailure {
    SignInFailureKind kind;
    QString message;

    friend bool operator==(const SignInFailure&, const SignInFailure&) = default;
};

template <typename T>
using SignInResult = std::expected<T, SignInFailure>;

template <typename T>
using SignInReply = std::function<void(SignInResult<T>)>;

/// A browser sign-in's wait ended in the loopback listener's own words: a
/// cancel is `Cancelled`, its timeout `Expired`, and anything else (the
/// port was taken) a real failure that keeps its message.
[[nodiscard]] SignInFailure loopbackWaitFailure(const QString& message);

/// The callback's `error` parameter: only a refusal counts as declined.
/// Nothing when the callback did not fail that way.
[[nodiscard]] std::optional<SignInFailure> callbackFailure(
    const std::map<QString, QString>& params);

/// An OAuth error from a token endpoint. A code redeemed too late
/// (`invalid_grant`) is an expired request; any other answer is the
/// provider's own refusal and keeps its reason.
[[nodiscard]] SignInFailure tokenEndpointFailure(const QString& code, const QString& description);

/// What the local-account form says about a failed sign-in. `status` is the
/// server's HTTP status, or 0 when it never answered.
enum class LocalSignInProblem { BadCredentials, TooManyAttempts, CannotConnect };
[[nodiscard]] LocalSignInProblem localSignInProblem(int status) noexcept;

}  // namespace halo::core
