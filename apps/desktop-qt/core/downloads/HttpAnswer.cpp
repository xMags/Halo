#include "downloads/HttpAnswer.h"

#include <QRegularExpression>

#include <algorithm>
#include <array>
#include <string_view>

namespace halo::core::downloads {

using Qt::Literals::StringLiterals::operator""_s;

std::optional<ContentRange> parseContentRange(const QString& value) {
    static const QRegularExpression pattern(u"^bytes (\\d+)-(\\d+)/(\\d+)\\z"_s);
    const auto match = pattern.match(value.trimmed());
    if (!match.hasMatch()) {
        return std::nullopt;
    }
    // A number too large to hold refuses the header; it is not read as 0.
    bool startOk = false;
    bool endOk = false;
    bool totalOk = false;
    const ContentRange range{match.captured(1).toULongLong(&startOk),
                             match.captured(2).toULongLong(&endOk),
                             match.captured(3).toULongLong(&totalOk)};
    if (!startOk || !endOk || !totalOk) {
        return std::nullopt;
    }
    if (range.end < range.start || range.total == 0 || range.end >= range.total) {
        return std::nullopt;
    }
    return range;
}

QString validatorOf(const QByteArray& etag, const QByteArray& lastModified) {
    if (!etag.isEmpty() && !etag.startsWith("W/")) {
        return QString::fromLatin1(etag);
    }
    return QString::fromLatin1(lastModified);
}

bool continuesObject(const std::optional<ContentRange>& range, const QByteArray& contentLength,
                     const QString& freshValidator, const ExpectedRange& expected) {
    if (!range || range->start != expected.start) {
        return false;
    }
    if (expected.total != 0 && range->total != expected.total) {
        return false;
    }
    // A length that cannot be read says nothing; one that can must match.
    bool readable = false;
    const quint64 length = contentLength.trimmed().toULongLong(&readable);
    if (readable && length != range->end - range->start + 1) {
        return false;
    }
    return expected.validator.isEmpty() || freshValidator.isEmpty() ||
           freshValidator == expected.validator;
}

bool ownedByTransfer(QByteArrayView name) {
    static constexpr std::array<std::string_view, 14> kOwned{
        "accept-encoding",     "connection",       "content-length", "host",
        "if-range",            "keep-alive",       "proxy-authenticate",
        "proxy-authorization", "proxy-connection", "range",
        "te",                  "trailer",          "transfer-encoding",
        "upgrade"};
    const QByteArray lower = name.toByteArray().trimmed().toLower();
    return std::ranges::any_of(kOwned, [&lower](std::string_view owned) {
        return QByteArrayView(lower) ==
               QByteArrayView(owned.data(), static_cast<qsizetype>(owned.size()));
    });
}

Classified classify(int status) {
    if (status == 200 || status == 206) {
        return {Verdict::Ok, Failure::Unknown};
    }
    if (status == 401 || status == 403) {
        return {Verdict::Permanent, Failure::SourceExpired};
    }
    if (status == 416) {
        return {Verdict::Permanent, Failure::InvalidRange};
    }
    if (status == 408 || status == 425 || status == 429 || (status >= 500 && status <= 599)) {
        return {Verdict::Retryable, Failure::ServerUnavailable};
    }
    return {Verdict::Permanent, Failure::SourceRejected};
}

}  // namespace halo::core::downloads
