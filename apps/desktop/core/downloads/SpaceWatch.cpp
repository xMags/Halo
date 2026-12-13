#include "downloads/SpaceWatch.h"

#include <QStorageInfo>

#include <algorithm>
#include <utility>

namespace halo::core::downloads {

quint64 spaceNeeded(bool preallocated, quint64 chunk, quint64 received, quint64 total,
                    std::optional<quint64> sizeHint) {
    if (preallocated) {
        return chunk;
    }
    const quint64 expected = total > 0 ? total : sizeHint.value_or(0);
    const quint64 remaining = expected > received ? expected - received : 0;
    return std::max(remaining, chunk);
}

SpaceWatch::SpaceWatch(QString folder, quint64 reserve, qint64 intervalMs)
    : folder_(std::move(folder)), reserve_(reserve), intervalMs_(intervalMs) {}

bool SpaceWatch::admit(quint64 chunk, quint64 needed, qint64 nowMs) {
    unchecked_ += chunk;
    if (lastCheck_.has_value() && unchecked_ < kSpaceCheckBytes &&
        nowMs - *lastCheck_ < intervalMs_) {
        return true;
    }
    unchecked_ = 0;
    lastCheck_ = nowMs;
    const QStorageInfo storage(folder_);
    // A volume that cannot be asked is not refused: the write itself fails
    // if it is really full.
    if (!storage.isValid() || storage.bytesAvailable() < 0) {
        return true;
    }
    const auto available = static_cast<quint64>(storage.bytesAvailable());
    return available >= reserve_ && available - reserve_ >= needed;
}

}  // namespace halo::core::downloads
