#include "auth/ServerAddress.h"

#include <QRegularExpression>
#include <QUrl>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

bool isLoopback(const QString& host) {
    return host == u"127.0.0.1"_s || host == u"localhost"_s || host == u"::1"_s;
}

std::expected<QString, AddressProblem> normalize(const QString& value) {
    QUrl url(value, QUrl::StrictMode);
    if (!url.isValid() || url.scheme().isEmpty() || url.host().isEmpty()) {
        return std::unexpected(AddressProblem::NotAddress);
    }
    const bool secure = url.scheme() == u"https"_s;
    if (!secure && !(url.scheme() == u"http"_s && isLoopback(url.host()))) {
        return std::unexpected(AddressProblem::NotHttps);
    }
    if (!url.userInfo().isEmpty() || url.hasQuery() || url.hasFragment()) {
        return std::unexpected(AddressProblem::ExtraParts);
    }
    if (url.port() == (secure ? 443 : 80)) {
        url.setPort(-1);
    }
    QString text = url.toString(QUrl::FullyEncoded);
    while (text.endsWith(u'/')) {
        text.chop(1);
    }
    return text;
}

}  // namespace

std::expected<QString, AddressProblem> parseServerUrl(const QString& raw) {
    const QString value = raw.trimmed();
    if (value.isEmpty()) {
        return std::unexpected(AddressProblem::Empty);
    }
    return normalize(value);
}

std::expected<QString, AddressProblem> parseServerAddress(const QString& raw) {
    QString value = raw.trimmed();
    if (value.isEmpty()) {
        return std::unexpected(AddressProblem::Empty);
    }
    static const QRegularExpression scheme(u"^[a-z][a-z0-9+.-]*://"_s,
                                           QRegularExpression::CaseInsensitiveOption);
    if (!scheme.match(value).hasMatch()) {
        value = u"https://"_s + value;
    }
    return normalize(value);
}

}  // namespace halo::core
