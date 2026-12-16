#pragma once

#include "error/Error.h"

#include <QString>

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>

namespace halo::platform {

/// What the installer's update service hands back about one newer release;
/// read by the app, passed back unchanged to `download` and `restartInto`.
struct UpdateOffer {
    QString version;
    /// The size of the full package, in bytes (a delta, when one applies, is
    /// smaller); 0 when the feed does not say.
    std::int64_t bytes = 0;
    /// The installer's own description of the release. Opaque to the app.
    std::shared_ptr<const void> detail;
};

/// The installed app's own updates, through the installer that installed it
/// (Velopack: the Windows installer, and on Linux the AppImage, which updates
/// in place). Every call but `available` and `installedVersion`
/// blocks on the network or the disk: call them off the GUI thread, one at a
/// time, from one thread.
class Updater {
public:
    Updater() = default;
    virtual ~Updater() = default;

    Updater(const Updater&) = delete;
    Updater& operator=(const Updater&) = delete;
    Updater(Updater&&) = delete;
    Updater& operator=(Updater&&) = delete;

    /// False for a copy the installer did not install (a build folder, a
    /// portable copy, a Linux build run outside its AppImage, another
    /// system): it is never updated.
    [[nodiscard]] virtual bool available() const = 0;
    /// The installed version; empty when not `available`.
    [[nodiscard]] virtual QString installedVersion() const = 0;
    /// A release newer than the installed one, or none.
    [[nodiscard]] virtual core::Result<std::optional<UpdateOffer>> check() = 0;
    /// Downloads the release into the installer's packages folder.
    /// `progress` gets 0 to 100, on this thread.
    [[nodiscard]] virtual core::Result<void> download(const UpdateOffer& offer,
                                                      const std::function<void(int)>& progress) = 0;
    /// Starts the installer's updater, which waits for this process to end,
    /// applies the release and starts the app again. The caller then quits
    /// within a minute. On Linux an AppImage in a folder the person cannot
    /// write asks for an administrator's password (`pkexec`) as it applies.
    [[nodiscard]] virtual core::Result<void> restartInto(const UpdateOffer& offer) = 0;
};

/// The updater of this installation: releases are read from the GitHub
/// repository `feed` names (`https://github.com/owner/repo`), or from a
/// folder or other URL of release files. Never null; not `available` where
/// the app was not installed by the installer.
[[nodiscard]] std::unique_ptr<Updater> makeUpdater(const QString& feed);

/// The installer's start-up step, the first thing `main` does after the
/// process hardening: when the installer starts the app to run one of its
/// hooks (install, update, uninstall) it ends the process here, and a
/// release downloaded earlier is applied before the app starts. Nothing on
/// systems without Velopack.
void runInstallerHooks();

}  // namespace halo::platform
