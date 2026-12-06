#pragma once

#include <QString>

#include <functional>
#include <optional>

namespace halo::platform {

/// Keeps other programs' hook DLLs out of this process.
///
/// On-screen overlays such as RivaTuner Statistics Server (MSI Afterburner's
/// FPS counter) load a DLL into every program that draws with the GPU through
/// a global window hook, then patch its Direct3D calls. mpv draws every video
/// frame in this process, so such a hook runs on each frame, and a fault in
/// it takes the whole app down in the middle of playback. Windows lets a
/// process refuse these legacy extension points (global window-hook DLLs,
/// AppInit DLLs and Winsock LSPs).
///
/// The policy only stops DLLs that have not loaded yet, and a hook DLL loads
/// the first time this process handles window messages, so this must be the
/// first thing `main` does, before any window exists. What it costs: legacy
/// (pre-TSF) input methods and tools that work by injecting a hook DLL cannot
/// load into this process.
///
/// Returns why it could not, or nothing when it did (or when the platform
/// has no such policy). A failure leaves the process as it would have been.
[[nodiscard]] std::optional<QString> refuseExtensionPoints();

/// Writes a line about an unexpected termination to `record` before the
/// process goes down. `record` must be safe to call from any thread and must
/// not throw. An unhandled exception (Windows) is appended to `crashFile`
/// directly instead: it may come with a corrupt or locked heap, so that path
/// allocates nothing and opens nothing: `crashFile` is opened here and held
/// for the rest of the run, and the line is written to it with one system
/// call, in `record`'s line format. `crashFile`'s folder must exist.
/// Installed once; a second call replaces the first.
void installCrashRecorder(std::function<void(const QString&)> record, const QString& crashFile);

}  // namespace halo::platform
