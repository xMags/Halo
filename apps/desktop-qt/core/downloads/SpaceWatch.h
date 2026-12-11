#pragma once

#include <QString>
#include <QtGlobal>

#include <optional>

namespace halo::core::downloads {

/// Bytes written between two looks at the volume's free space, at most.
inline constexpr quint64 kSpaceCheckBytes = 8ULL * 1024 * 1024;

/// What the volume must still take for a download to finish: only the next
/// chunk when the part already holds its whole length on disk, else what is
/// still to come (by the stated size, or the add-on's estimate when the
/// source states none), and never less than the chunk in hand.
[[nodiscard]] quint64 spaceNeeded(bool preallocated, quint64 chunk, quint64 received, quint64 total,
                                  std::optional<quint64> sizeHint);

/// Watches a volume's free space while a download writes to it. It looks
/// every `kSpaceCheckBytes` written or every `intervalMs`, whichever comes
/// first, rather than on every chunk: the reserve absorbs what lands in
/// between, and a source that never states its size still cannot eat into it.
/// The engine's thread only.
class SpaceWatch {
public:
    SpaceWatch(QString folder, quint64 reserve, qint64 intervalMs);

    /// False once the volume no longer has room for `needed` more bytes and
    /// the reserve. `nowMs` is any steady clock the caller keeps.
    [[nodiscard]] bool admit(quint64 chunk, quint64 needed, qint64 nowMs);

private:
    QString folder_;
    quint64 reserve_ = 0;
    qint64 intervalMs_ = 0;
    quint64 unchecked_ = 0;
    std::optional<qint64> lastCheck_;
};

}  // namespace halo::core::downloads
