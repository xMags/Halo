#include "auth/SignInAddon.h"

namespace halo::core {

// The public build's answer. A local build compiles its own definition
// instead of this file (see `core/CMakeLists.txt`).
std::vector<std::unique_ptr<SignInAddon>> installedSignInAddons(const SignInAddonDependencies&) {
    return {};
}

}  // namespace halo::core
