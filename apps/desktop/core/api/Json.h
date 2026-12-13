#pragma once

#include "error/Error.h"

#include <QByteArray>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>

#include <optional>

namespace halo::core::json {

/// Parses a response body as JSON; anything that is not one value is an
/// `InvalidResponse`.
[[nodiscard]] Result<QJsonDocument> parse(const QByteArray& body);

/// A body that must be a JSON object.
[[nodiscard]] Result<QJsonObject> parseObject(const QByteArray& body);

/// A body that must be a JSON array.
[[nodiscard]] Result<QJsonArray> parseArray(const QByteArray& body);

/// `object[key]` when it is a string, else nothing. An empty string counts.
[[nodiscard]] std::optional<QString> optionalString(const QJsonObject& object, const QString& key);

/// `object[key]` when it is a number, else nothing. JSON numbers are
/// doubles, so a whole number beyond 2^53 loses precision; timestamps in
/// milliseconds are far below that.
[[nodiscard]] std::optional<qint64> optionalInteger(const QJsonObject& object, const QString& key);

[[nodiscard]] std::optional<double> optionalNumber(const QJsonObject& object, const QString& key);

/// `object[key]` when it is a boolean, else `fallback`.
[[nodiscard]] bool booleanOr(const QJsonObject& object, const QString& key, bool fallback);

/// The error for a field the contract promises and the answer lacks.
[[nodiscard]] Error missingField(const QString& what, const QString& key);

}  // namespace halo::core::json
