#include "models/SheetSubject.h"

#include "browse/DetailFacts.h"

#include <QJsonArray>
#include <QJsonValue>

#include <optional>

namespace halo::app {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

QString text(const QJsonObject& object, const QString& key) {
    return object.value(key).isString() ? object.value(key).toString() : QString();
}

std::optional<int> numberOf(const QJsonObject& object, const QString& key) {
    return object.value(key).isDouble() ? std::optional(object.value(key).toInt()) : std::nullopt;
}

}  // namespace

QVariantMap completeSheetSubject(QVariantMap subject, const QJsonObject& meta) {
    const QString name = text(meta, u"name"_s);
    if (!name.isEmpty()) {
        subject.insert(u"showName"_s, name);
        if (subject.value(u"title"_s).toString().isEmpty()) {
            subject.insert(u"title"_s, name);
        }
    }
    const QString videoId = subject.value(u"videoId"_s).toString();
    for (const QJsonValue& value : meta.value(u"videos"_s).toArray()) {
        const QJsonObject video = value.toObject();
        if (videoId.isEmpty() || text(video, u"id"_s) != videoId) {
            continue;
        }
        const QString episode =
            !text(video, u"title"_s).isEmpty() ? text(video, u"title"_s) : text(video, u"name"_s);
        if (!episode.isEmpty()) {
            subject.insert(u"title"_s, episode);
        }
        if (const auto tag =
                core::episodeTag(numberOf(video, u"season"_s), numberOf(video, u"episode"_s))) {
            subject.insert(u"episodeLabel"_s, *tag);
        }
        break;
    }
    if (const QString poster = text(meta, u"poster"_s); !poster.isEmpty()) {
        subject.insert(u"poster"_s, poster);
    }
    if (!subject.contains(u"runtimeMinutes"_s)) {
        if (const auto minutes = core::runtimeMinutes(text(meta, u"runtime"_s))) {
            subject.insert(u"runtimeMinutes"_s, *minutes);
        }
    }
    return subject;
}

bool sheetSubjectIncomplete(const QVariantMap& subject) {
    if (subject.value(u"poster"_s).toString().isEmpty()) {
        return true;
    }
    return subject.value(u"type"_s).toString() == u"series"_s &&
           subject.value(u"episodeLabel"_s).toString().isEmpty();
}

}  // namespace halo::app
