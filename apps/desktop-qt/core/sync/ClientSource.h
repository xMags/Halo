#pragma once

#include "api/HaloClient.h"

#include <functional>

namespace halo::core {

/// Where a repository gets the account's client: it changes with the
/// session, and is null while signed out.
using ClientSource = std::function<HaloClient*()>;

}  // namespace halo::core
