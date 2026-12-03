#pragma once

class QFile;

namespace halo::core::downloads {

/// Pushes everything written to `file` through the operating system's cache
/// to the disk (after `QFile::flush`). False when it could not.
[[nodiscard]] bool syncFile(QFile& file);

}  // namespace halo::core::downloads
