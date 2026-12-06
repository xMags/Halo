#include "rules/RequestHeaders.h"

#include <QRegularExpression>
#include <QSet>

namespace halo::core {

using Qt::Literals::StringLiterals::operator""_s;

namespace {

constexpr int kMaxHeaders = 64;
constexpr qsizetype kMaxNameLength = 128;
constexpr qsizetype kMaxValueLength = 4096;

/// Lowercase names the player or the connection owns.
bool ownedByPlayer(const QString& lowerName) {
    static const QSet<QString> names{u"host"_s,
                                     u"range"_s,
                                     u"content-length"_s,
                                     u"connection"_s,
                                     u"transfer-encoding"_s,
                                     u"accept-encoding"_s};
    return names.contains(lowerName);
}

bool isToken(const QString& name) {
    static const QRegularExpression pattern(u"^[A-Za-z0-9!#$%&'*+.^_`|~-]+\\z"_s);
    return pattern.match(name).hasMatch();
}

bool breaksOutOfItsLine(const QString& value) {
    return value.contains(u'\r') || value.contains(u'\n') || value.contains(QChar(u'\0'));
}

}  // namespace

QList<QPair<QString, QString>> playbackHeaders(const QJsonObject& raw) {
    QList<QPair<QString, QString>> headers;
    int examined = 0;
    for (auto it = raw.begin(); it != raw.end() && examined < kMaxHeaders; ++it, ++examined) {
        const QString& name = it.key();
        if (name.size() > kMaxNameLength || !isToken(name) || ownedByPlayer(name.toLower())) {
            continue;
        }
        if (!it.value().isString()) {
            continue;
        }
        const QString value = it.value().toString();
        if (value.size() > kMaxValueLength || breaksOutOfItsLine(value)) {
            continue;
        }
        headers.append({name, value});
    }
    return headers;
}

QStringList headerLines(const QJsonObject& raw) {
    QStringList lines;
    for (const auto& [name, value] : playbackHeaders(raw)) {
        lines.append(name + u": "_s + value);
    }
    return lines;
}

QList<QPair<QByteArray, QByteArray>> headersFromLines(const QStringList& lines) {
    QList<QPair<QByteArray, QByteArray>> pairs;
    for (const QString& line : lines) {
        const qsizetype colon = line.indexOf(u':');
        if (colon <= 0) {
            continue;
        }
        pairs.append({line.left(colon).toLatin1(), line.mid(colon + 1).trimmed().toLatin1()});
    }
    return pairs;
}

}  // namespace halo::core
