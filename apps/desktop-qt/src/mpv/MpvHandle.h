#pragma once

#include "mpv/MpvApi.h"

#include <QString>

#include <memory>
#include <span>
#include <utility>

namespace halo::mpv {

/// Owns one `mpv_handle`. The player (GUI thread) and the video renderer
/// (render thread) each hold a shared reference, so the handle is destroyed
/// only after the last user lets go, whichever thread that is. The renderer
/// frees its render context before dropping its reference, which is the order
/// libmpv requires.
class MpvHandle {
public:
    using Option = std::pair<const char*, const char*>;

    /// Creates and initializes a handle with the given options applied first.
    /// Returns null and fills `error` on failure.
    [[nodiscard]] static std::shared_ptr<MpvHandle> create(
        std::shared_ptr<const MpvApi> api, std::span<const Option> options, QString& error);

    /// Construction is reserved for `create()`.
    struct Key {
        explicit Key() = default;
    };
    MpvHandle(Key, std::shared_ptr<const MpvApi> api, mpv_handle* handle) noexcept;
    ~MpvHandle();
    MpvHandle(const MpvHandle&) = delete;
    MpvHandle& operator=(const MpvHandle&) = delete;

    [[nodiscard]] mpv_handle* get() const noexcept { return handle_; }
    [[nodiscard]] const MpvApi& api() const noexcept { return *api_; }

private:
    std::shared_ptr<const MpvApi> api_;
    mpv_handle* handle_;
};

}  // namespace halo::mpv
