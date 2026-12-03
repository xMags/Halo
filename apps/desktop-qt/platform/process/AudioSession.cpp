#include "process/AudioSession.h"

#include <QtGlobal>

#ifdef Q_OS_WIN
// clang-format off
#include <windows.h>
#include <audiopolicy.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>
// clang-format on

#include <algorithm>
#endif

namespace halo::platform {

#ifdef Q_OS_WIN

namespace {

/// A COM interface pointer released when it goes out of scope.
template <typename T>
class ComPtr {
public:
    ComPtr() = default;
    ComPtr(const ComPtr&) = delete;
    ComPtr& operator=(const ComPtr&) = delete;
    ~ComPtr() {
        if (pointer_ != nullptr) {
            pointer_->Release();
        }
    }
    T** put() { return &pointer_; }
    T* get() const { return pointer_; }
    T* operator->() const { return pointer_; }
    explicit operator bool() const { return pointer_ != nullptr; }

private:
    T* pointer_ = nullptr;
};

/// COM for the current thread, balanced on exit. A thread already in another
/// apartment answers RPC_E_CHANGED_MODE: COM is still usable there, but that
/// call must not be balanced.
class ComScope {
public:
    ComScope() : initialized_(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) {}
    ComScope(const ComScope&) = delete;
    ComScope& operator=(const ComScope&) = delete;
    ~ComScope() {
        if (initialized_) {
            CoUninitialize();
        }
    }

private:
    bool initialized_;
};

/// Runs `each` on every session of this process on the default output; true
/// when it answered true for at least one.
template <typename Each>
bool forProcessSessions(Each each) {
    const ComScope com;
    ComPtr<IMMDeviceEnumerator> enumerator;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                                __uuidof(IMMDeviceEnumerator),
                                reinterpret_cast<void**>(enumerator.put())))) {
        return false;
    }
    ComPtr<IMMDevice> device;
    if (FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, device.put()))) {
        return false;
    }
    ComPtr<IAudioSessionManager2> manager;
    if (FAILED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_INPROC_SERVER, nullptr,
                                reinterpret_cast<void**>(manager.put())))) {
        return false;
    }
    ComPtr<IAudioSessionEnumerator> sessions;
    if (FAILED(manager->GetSessionEnumerator(sessions.put()))) {
        return false;
    }
    int count = 0;
    if (FAILED(sessions->GetCount(&count))) {
        return false;
    }
    const DWORD process = GetCurrentProcessId();
    bool matched = false;
    for (int index = 0; index < count; ++index) {
        ComPtr<IAudioSessionControl> control;
        if (FAILED(sessions->GetSession(index, control.put()))) {
            continue;
        }
        ComPtr<IAudioSessionControl2> owned;
        if (FAILED(control->QueryInterface(__uuidof(IAudioSessionControl2),
                                           reinterpret_cast<void**>(owned.put())))) {
            continue;
        }
        DWORD owner = 0;
        if (FAILED(owned->GetProcessId(&owner)) || owner != process) {
            continue;
        }
        ComPtr<ISimpleAudioVolume> volume;
        if (FAILED(control->QueryInterface(__uuidof(ISimpleAudioVolume),
                                           reinterpret_cast<void**>(volume.put())))) {
            continue;
        }
        matched = each(*volume.get()) || matched;
    }
    return matched;
}

}  // namespace

std::optional<SessionVolume> readAudioSession() {
    std::optional<SessionVolume> result;
    forProcessSessions([&result](ISimpleAudioVolume& session) {
        float volume = 0.0F;
        BOOL muted = FALSE;
        if (FAILED(session.GetMasterVolume(&volume)) || FAILED(session.GetMute(&muted))) {
            return false;
        }
        result = SessionVolume{std::clamp(volume, 0.0F, 1.0F), muted != FALSE};
        return true;
    });
    return result;
}

bool setAudioSessionVolume(float volume, bool unmute) {
    const float level = std::clamp(volume, 0.0F, 1.0F);
    return forProcessSessions([level, unmute](ISimpleAudioVolume& session) {
        if (FAILED(session.SetMasterVolume(level, nullptr))) {
            return false;
        }
        return !unmute || SUCCEEDED(session.SetMute(FALSE, nullptr));
    });
}

#else

std::optional<SessionVolume> readAudioSession() {
    return std::nullopt;
}

bool setAudioSessionVolume(float, bool) {
    return false;
}

#endif

}  // namespace halo::platform
