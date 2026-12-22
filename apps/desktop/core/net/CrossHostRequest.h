#pragma once

#include "net/HttpTransport.h"

#include <memory>

namespace halo::core {

/// Sends `request` and follows its redirects to other hosts too, which a
/// transport by itself does not: a request may carry a sign-in. For what
/// add-ons answer and link to, which often sits on a host of its own.
///
/// Once a hop has left the first host only `Accept` and `Range` go along, so
/// the headers a stream asks for never reach another one. The answer names
/// where it ended (`finalUrl`); a redirect that must not be followed (too many
/// of them, or down from https) is itself the answer. The request's timeout
/// covers every hop together. As with `send`, a transport that goes away takes
/// the request with it, unanswered.
[[nodiscard]] std::shared_ptr<HttpCall> sendAcrossHosts(
    const std::shared_ptr<HttpTransport>& transport, HttpRequest request, HttpCallback callback);

}  // namespace halo::core
