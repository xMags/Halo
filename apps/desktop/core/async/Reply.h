#pragma once

#include "error/Error.h"
#include "net/HttpTransport.h"

#include <functional>
#include <memory>

namespace halo::core {

/// How an asynchronous operation reports back: once, on the calling thread,
/// from the event loop, never from inside the call that started it. A
/// cancelled operation reports `ErrorKind::Cancelled`.
template <typename T>
using Reply = std::function<void(Result<T>)>;

/// An operation in flight; `cancel` calls it off.
using Call = std::shared_ptr<HttpCall>;

}  // namespace halo::core
