#pragma once

#include <QString>

#include <optional>

namespace halo::core {

/// Add-on entries that are actions, not titles or videos, and never reach a
/// row. Some add-ons put destructive actions into their catalogs as fake
/// items (MediaFusion's "Delete all files", whose one stream deletes every
/// file in the debrid account when played). Halo is a player: no add-on gets
/// to offer that as something to watch. Both halves are dropped wherever
/// add-on data enters the app: the catalog entry, and any stream that would
/// act.
///
/// The same rule as `packages/core/src/addon/actionEntries.ts`, held to the
/// shared cases in `packages/core/test/vectors/action-entries.json`.

/// A catalog entry that is an action: its id is `dl` and lower-case letters
/// only, or its name reads as a bulk or destructive action.
[[nodiscard]] bool isActionEntry(const QString& id, const std::optional<QString>& name);

/// A stream that would act instead of playing: its link performs an action,
/// or its name, title or description reads as one.
[[nodiscard]] bool isActionStream(const std::optional<QString>& url,
                                  const std::optional<QString>& name,
                                  const std::optional<QString>& title,
                                  const std::optional<QString>& description);

}  // namespace halo::core
