#pragma once

#include <optional>

namespace halo::platform {

/// This process's own session in the Windows Volume Mixer. libmpv plays
/// through a shared-mode WASAPI session owned by this process; driving that
/// session's volume (rather than mpv's software gain) makes the player's
/// slider and the mixer's Halo slider the same control, and Windows keeps the
/// level between launches. The endpoint volume other programs use is never
/// touched. Where there is no such mixer (everywhere but Windows), reading
/// finds no session and setting does nothing, so callers fall back to mpv's
/// own volume. Call from one thread (the GUI thread).
struct SessionVolume {
    /// 0.0 to 1.0.
    float volume = 1.0F;
    bool muted = false;
};

/// The session's level, or nothing while this process has no session (it
/// exists only once audio is flowing).
[[nodiscard]] std::optional<SessionVolume> readAudioSession();

/// Sets the session level, and with `unmute` lifts a mute set from the mixer.
/// False when there is no session to set, so the caller can fall back.
[[nodiscard]] bool setAudioSessionVolume(float volume, bool unmute);

}  // namespace halo::platform
