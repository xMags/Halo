#include "rules/Descriptions.h"

#include <QJsonValue>

namespace halo::core {

using Qt::Literals::StringLiterals::operator""_s;

namespace {

/// Cinemeta cuts longer descriptions to 230 characters plus `...`. The exact
/// length tells a cut one from a text that trails off on purpose.
constexpr qsizetype kCutLength = 233;
constexpr QStringView kCutMark = u"...";
constexpr QChar kEllipsis = u'\u2026';

}  // namespace

QString endAtWord(const QString& description) {
    if (description.size() != kCutLength || !description.endsWith(kCutMark)) {
        return description;
    }

    const qsizetype lastSpace = description.lastIndexOf(u' ');
    if (lastSpace <= 0) {
        return description;
    }
    return description.first(lastSpace) + kEllipsis;
}

QJsonObject withWholeWords(QJsonObject meta) {
    const QJsonValue description = meta.value(u"description"_s);
    if (description.isString()) {
        meta.insert(u"description"_s, endAtWord(description.toString()));
    }
    return meta;
}

}  // namespace halo::core
