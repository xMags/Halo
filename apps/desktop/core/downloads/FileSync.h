#pragma once

class QFile;

namespace halo::core::downloads {

/// Pushes everything written to `file` through the operating system's cache
/// to the disk (after `QFile::flush`). False when it could not.
[[nodiscard]] bool syncFile(QFile& file);

/// Asks the volume to keep `file` sparse, so stretching it to its full length
/// does not make the system write zeros over the gap before a write far into
/// it. Volumes without sparse files (FAT, exFAT) refuse, and the file is then
/// extended as usual. Best effort: nothing depends on it succeeding.
void markSparse(QFile& file);

/// Whether the file's whole length already holds space on the volume, so a
/// write inside it needs no more. False for a sparse file, and wherever it
/// cannot be told (which then counts every byte still to come).
[[nodiscard]] bool isPreallocated(QFile& file);

}  // namespace halo::core::downloads
