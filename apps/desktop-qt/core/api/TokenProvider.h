#pragma once

#include "error/Error.h"

#include <QString>

#include <functional>
#include <optional>

namespace halo::core {

/// What a token provider answers: a token, nothing (signed out, or the
/// server definitively refused the session), or an error (the question
/// could not be put, such as no network).
using TokenCallback = std::function<void(Result<std::optional<QString>>)>;

/// Supplies the bearer token for the API client, which holds no auth state
/// of its own. The provider owns expiry and refresh policy; the client only
/// asks. Callbacks run on the calling thread, and may run before the call
/// returns.
class TokenProvider {
public:
    TokenProvider() = default;
    TokenProvider(const TokenProvider&) = delete;
    TokenProvider& operator=(const TokenProvider&) = delete;
    virtual ~TokenProvider() = default;

    /// The current token, refreshed first when it is about to expire. An
    /// empty answer means requests go out unauthenticated.
    virtual void accessToken(TokenCallback callback) = 0;

    /// Forces a refresh; concurrent callers share one request. An empty
    /// answer means the session is dead (the refresh was rejected) and the
    /// provider has already dropped it; an error means the refresh could not
    /// be tried, which never ends a session.
    virtual void refresh(TokenCallback callback) = 0;
};

}  // namespace halo::core
