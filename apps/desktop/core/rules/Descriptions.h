#pragma once

#include <QJsonObject>
#include <QString>

namespace halo::core {

/// Ends a description that Cinemeta cut off at its last whole word; any other
/// text stays as it is.
///
/// The same rule as `packages/core/src/addon/descriptions.ts`, held to the
/// shared cases in `packages/core/test/vectors/descriptions.json`.
[[nodiscard]] QString endAtWord(const QString& description);

/// The title with its description ended that way, when it has one.
[[nodiscard]] QJsonObject withWholeWords(QJsonObject meta);

}  // namespace halo::core
