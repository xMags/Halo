#pragma once

#include <QString>
#include <QStringList>

namespace halo::core::downloads {

/// Keeps file deletion and playback inside the folders this device has used
/// for downloads. The index is plain JSON that any corruption or edit can
/// reach, so the root path a record carries is never trusted on its own.
/// The same rules as `containment.rs`; the lexical parts understand Windows
/// and POSIX spellings on every platform, so they are tested on both.

/// True when both name the same location, compared without touching disk
/// (case-insensitively, `.` dropped, `..` applied; verbatim `\\?\` and plain
/// forms of one drive agree).
[[nodiscard]] bool samePath(const QString& left, const QString& right);

/// True when `candidate` sits inside one of the roots, compared component by
/// component so a sibling folder with a shared prefix does not match. Purely
/// lexical: a caller about to delete must resolve links first
/// (`ensureWithinRoots`), or a junction inside a root escapes it.
[[nodiscard]] bool isWithinApprovedRoot(const QString& candidate, const QStringList& roots);

/// Drops the `\\?\` prefix a canonical path can carry, so paths shown to the
/// user and stored in config read the way Explorer writes them.
[[nodiscard]] QString stripVerbatim(const QString& path);

/// The path the system actually resolves to, with links followed; empty when
/// it cannot be (including a file that is not there).
[[nodiscard]] QString realPath(const QString& path);

/// A folder the user picked may itself be a junction. Keeping both the
/// literal and the resolved form means such a choice still matches, while a
/// link planted underneath a root resolves out of the set.
[[nodiscard]] QStringList resolveRoots(const QStringList& roots);

/// Whether a path may be deleted or played: inside the roots lexically, not
/// a link itself, and not resolving outside them through a linked parent.
[[nodiscard]] bool isContained(const QString& path, const QStringList& resolvedRoots);

}  // namespace halo::core::downloads
