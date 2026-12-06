#pragma once

#include "api/Backend.h"
#include "api/HaloClient.h"

#include <functional>

namespace halo::core {

/// Where a repository gets the backend that answers for the session: the
/// account's client, or the device's own backend without an account. It
/// changes with the session, and is null while signed out.
using BackendSource = std::function<Backend*()>;

/// Where the account's client comes from, for calls only an account has
/// (the admin's global add-ons). Null without an account.
using ClientSource = std::function<HaloClient*()>;

}  // namespace halo::core
