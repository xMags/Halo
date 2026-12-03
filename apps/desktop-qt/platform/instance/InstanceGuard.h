#pragma once

#include <QLockFile>
#include <QString>

#include <chrono>
#include <memory>

namespace halo::platform {

/// One Halo Preview per user session. Two processes would share the
/// download index, the request vault and the part files, each overwriting the
/// other's state, so a process that does not own the claim stops before it
/// sets anything up.
///
/// On Windows the claim is a named mutex held until the process ends, however
/// it ends; elsewhere it is a lock file in the temporary folder.
class InstanceGuard {
public:
    enum class Claim {
        /// This process is the one Halo; the claim stays held until it exits.
        Owned,
        /// Another Halo holds it, at this privilege level or a higher one.
        HeldElsewhere,
        /// The system refused for another reason. Startup goes on.
        Unknown,
    };

    /// How long a recovery restart waits for the process it replaces to end.
    static constexpr std::chrono::milliseconds kRestartWait{10'000};

    /// `name` identifies the claim; the same name in two processes excludes.
    explicit InstanceGuard(QString name);
    ~InstanceGuard();
    InstanceGuard(const InstanceGuard&) = delete;
    InstanceGuard& operator=(const InstanceGuard&) = delete;

    /// Claims it. With a `wait`, a claim that is held waits for the holder to
    /// let go (a restart's predecessor ends and hands it over).
    [[nodiscard]] Claim claim(std::chrono::milliseconds wait = std::chrono::milliseconds{0});

private:
    QString name_;
#ifdef Q_OS_WIN
    void* mutex_ = nullptr;
#else
    std::unique_ptr<QLockFile> lock_;
#endif
};

}  // namespace halo::platform
