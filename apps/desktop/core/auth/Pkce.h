#pragma once

#include <QString>

namespace halo::core {

/// 32 random bytes from the system's generator, base64url without padding:
/// used for both the OAuth `state` and the PKCE verifier.
[[nodiscard]] QString randomToken();

/// The S256 challenge for a PKCE verifier (RFC 7636): the verifier's
/// SHA-256, base64url without padding.
[[nodiscard]] QString pkceChallenge(const QString& verifier);

}  // namespace halo::core
