#pragma once

#include <QString>

#include <mpv/client.h>

#include <memory>

class QLibrary;

namespace halo::mpv {

/// The libmpv entry points the app uses, resolved at run time so the app
/// starts (and can explain itself) when the library is missing, and so one
/// code path serves every platform without an import library.
///
/// Immutable once loaded. The library stays mapped for the life of the
/// process, which is what lets function pointers and the player outlive any
/// single owner without an unload race.
class MpvApi {
public:
    /// Loads libmpv once per process and returns the shared binding, or null
    /// when it cannot be loaded; `loadError()` then says why.
    [[nodiscard]] static std::shared_ptr<const MpvApi> shared();
    [[nodiscard]] static QString loadError();

    /// Construction is reserved for `shared()`; the key keeps `make_shared`
    /// usable without a public way to build an unloaded binding.
    struct Key {
        explicit Key() = default;
    };
    explicit MpvApi(Key);
    ~MpvApi();
    MpvApi(const MpvApi&) = delete;
    MpvApi& operator=(const MpvApi&) = delete;

    decltype(&mpv_create) create = nullptr;
    decltype(&mpv_initialize) initialize = nullptr;
    decltype(&mpv_terminate_destroy) terminateDestroy = nullptr;
    decltype(&mpv_set_option_string) setOptionString = nullptr;
    decltype(&mpv_set_property_string) setPropertyString = nullptr;
    decltype(&mpv_get_property_string) getPropertyString = nullptr;
    decltype(&mpv_observe_property) observeProperty = nullptr;
    decltype(&mpv_command) command = nullptr;
    decltype(&mpv_command_async) commandAsync = nullptr;
    decltype(&mpv_command_ret) commandRet = nullptr;
    decltype(&mpv_free_node_contents) freeNodeContents = nullptr;
    decltype(&mpv_wakeup) wakeup = nullptr;
    decltype(&mpv_wait_event) waitEvent = nullptr;
    decltype(&mpv_set_wakeup_callback) setWakeupCallback = nullptr;
    decltype(&mpv_free) free = nullptr;
    decltype(&mpv_error_string) errorString = nullptr;

    std::unique_ptr<QLibrary> library;
};

}  // namespace halo::mpv
