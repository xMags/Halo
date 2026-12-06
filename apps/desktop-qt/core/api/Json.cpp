#include "api/Json.h"

#include "api/Bounded.h"

#include <QJsonParseError>

#include <cmath>
#include <utility>

namespace halo::core::json {

Result<QJsonDocument> parse(const QByteArray& body) {
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(body, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        return std::unexpected(
            Error{ErrorKind::InvalidResponse,
                  QStringLiteral("the answer is not JSON: %1").arg(parseError.errorString())});
    }
    return document;
}

Result<QJsonObject> parseObject(const QByteArray& body) {
    auto document = parse(body);
    if (!document) {
        return std::unexpected(std::move(document.error()));
    }
    if (!document->isObject()) {
        return std::unexpected(
            Error{ErrorKind::InvalidResponse, QStringLiteral("the answer is not a JSON object")});
    }
    return document->object();
}

Result<QJsonArray> parseArray(const QByteArray& body) {
    auto document = parse(body);
    if (!document) {
        return std::unexpected(std::move(document.error()));
    }
    if (!document->isArray()) {
        return std::unexpected(
            Error{ErrorKind::InvalidResponse, QStringLiteral("the answer is not a JSON array")});
    }
    return document->array();
}

std::optional<QString> optionalString(const QJsonObject& object, const QString& key) {
    const QJsonValue value = object.value(key);
    if (!value.isString()) {
        return std::nullopt;
    }
    return value.toString();
}

std::optional<double> optionalNumber(const QJsonObject& object, const QString& key) {
    const QJsonValue value = object.value(key);
    if (!value.isDouble() || !std::isfinite(value.toDouble())) {
        return std::nullopt;
    }
    return value.toDouble();
}

std::optional<qint64> optionalInteger(const QJsonObject& object, const QString& key) {
    const std::optional<double> number = optionalNumber(object, key);
    if (!number.has_value()) {
        return std::nullopt;
    }
    return boundedCast<qint64>(std::round(*number));
}

bool booleanOr(const QJsonObject& object, const QString& key, bool fallback) {
    const QJsonValue value = object.value(key);
    return value.isBool() ? value.toBool() : fallback;
}

Error missingField(const QString& what, const QString& key) {
    return Error{ErrorKind::InvalidResponse,
                 QStringLiteral("%1 has no usable `%2`").arg(what, key)};
}

}  // namespace halo::core::json
