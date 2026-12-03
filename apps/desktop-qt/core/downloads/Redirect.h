#pragma once

#include <QString>
#include <QUrl>

#include <optional>

namespace halo::core::downloads {

/// Download transfers follow redirects themselves rather than letting the
/// HTTP stack do it, because the stack keeps custom source headers across
/// origins. Every hop is resolved and judged here. The same rules as
/// `redirect.rs`.

inline constexpr int kMaxRedirects = 5;

[[nodiscard]] bool isRedirectStatus(int status);

struct RedirectTarget {
    QUrl url;
    /// False when the hop leaves the current origin, which is the caller's
    /// signal to stop forwarding the source's request headers.
    bool sameOrigin = false;
};

/// Resolves one Location header against the URL that produced it. Nothing
/// when the hop must not be followed at all: too many hops, an unusable
/// Location, a scheme that is not http(s), or a step down out of https.
[[nodiscard]] std::optional<RedirectTarget> nextRedirectTarget(const QUrl& current,
                                                               const QString& location,
                                                               int hopsFollowed);

}  // namespace halo::core::downloads
