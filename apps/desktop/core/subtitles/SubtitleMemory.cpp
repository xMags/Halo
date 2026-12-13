#include "subtitles/SubtitleMemory.h"

#include "subtitles/Languages.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

const QString kKey = u"player/subtitleChoices"_s;

QString kindName(SubtitleChoice::Kind kind) {
    switch (kind) {
    case SubtitleChoice::Kind::Off:
        return u"off"_s;
    case SubtitleChoice::Kind::Embedded:
        return u"embedded"_s;
    case SubtitleChoice::Kind::External:
        return u"external"_s;
    }
    return u"off"_s;
}

std::optional<SubtitleChoice::Kind> kindFromName(const QString& name) {
    if (name == u"off"_s) {
        return SubtitleChoice::Kind::Off;
    }
    if (name == u"embedded"_s) {
        return SubtitleChoice::Kind::Embedded;
    }
    if (name == u"external"_s) {
        return SubtitleChoice::Kind::External;
    }
    return std::nullopt;
}

QJsonObject readAll(const QSettings& settings) {
    const QJsonDocument document =
        QJsonDocument::fromJson(settings.value(kKey).toString().toUtf8());
    return document.isObject() ? document.object() : QJsonObject();
}

std::optional<SubtitleChoice> choiceFrom(const QJsonValue& value) {
    const QJsonObject object = value.toObject();
    const auto kind = kindFromName(object.value(u"kind"_s).toString());
    if (!kind.has_value()) {
        return std::nullopt;
    }
    SubtitleChoice choice;
    choice.kind = *kind;
    choice.language = object.value(u"language"_s).toString();
    choice.trackName = object.value(u"trackName"_s).toString();
    choice.subtitleId = object.value(u"subtitleId"_s).toString();
    choice.updatedAt = static_cast<qint64>(object.value(u"updatedAt"_s).toDouble());
    return choice;
}

QJsonObject choiceToJson(const SubtitleChoice& choice) {
    return QJsonObject{{u"kind"_s, kindName(choice.kind)},
                       {u"language"_s, choice.language},
                       {u"trackName"_s, choice.trackName},
                       {u"subtitleId"_s, choice.subtitleId},
                       {u"updatedAt"_s, static_cast<double>(choice.updatedAt)}};
}

}  // namespace

QString addonSubtitleKey(const OfferedSubtitle& subtitle) {
    // Neither an add-on's id (a URL) nor a subtitle's id holds a line break.
    return subtitle.addonId + u'\n' + subtitle.id;
}

std::optional<int> findRememberedFileSubtitle(const SubtitleChoice& choice,
                                              const QList<FileSubtitle>& tracks) {
    const auto inLanguage = [&choice](const FileSubtitle& track) {
        return choice.language.isEmpty() || languageMatches(track.language, choice.language);
    };
    if (!choice.trackName.isEmpty()) {
        for (const FileSubtitle& track : tracks) {
            if (track.name == choice.trackName && inLanguage(track)) {
                return track.id;
            }
        }
    }
    if (choice.language.isEmpty()) {
        return std::nullopt;
    }
    for (const FileSubtitle& track : tracks) {
        if (languageMatches(track.language, choice.language)) {
            return track.id;
        }
    }
    return std::nullopt;
}

std::optional<qsizetype> findRememberedSubtitle(const QString& subtitleId,
                                                const QList<OfferedSubtitle>& offered) {
    if (subtitleId.isEmpty()) {
        return std::nullopt;
    }
    for (qsizetype index = 0; index < offered.size(); ++index) {
        if (addonSubtitleKey(offered.at(index)) == subtitleId) {
            return index;
        }
    }
    std::optional<qsizetype> bare;
    for (qsizetype index = 0; index < offered.size(); ++index) {
        if (offered.at(index).id != subtitleId) {
            continue;
        }
        if (bare.has_value()) {
            return std::nullopt;
        }
        bare = index;
    }
    return bare;
}

SubtitleMemory::SubtitleMemory(QSettings& settings) : settings_(settings) {}

std::optional<SubtitleChoice> SubtitleMemory::choice(const QString& videoId,
                                                     const QString& itemId) const {
    const QJsonObject all = readAll(settings_);
    if (const auto exact = choiceFrom(all.value(u"video:"_s + videoId))) {
        return exact;
    }
    return choiceFrom(all.value(u"item:"_s + itemId));
}

void SubtitleMemory::remember(const QString& videoId, const QString& itemId,
                              SubtitleChoice choice) {
    if (videoId.isEmpty() && itemId.isEmpty()) {
        return;
    }
    choice.updatedAt = QDateTime::currentMSecsSinceEpoch();
    QJsonObject all = readAll(settings_);
    const QJsonObject stamped = choiceToJson(choice);
    if (!videoId.isEmpty()) {
        all.insert(u"video:"_s + videoId, stamped);
    }
    if (!itemId.isEmpty()) {
        all.insert(u"item:"_s + itemId, stamped);
    }
    // Growth is capped: past the limit the oldest entries go.
    if (all.size() > kMaxEntries) {
        QList<std::pair<qint64, QString>> byAge;
        for (auto it = all.begin(); it != all.end(); ++it) {
            byAge.append(
                {static_cast<qint64>(it.value().toObject().value(u"updatedAt"_s).toDouble()),
                 it.key()});
        }
        std::ranges::sort(byAge);
        for (qsizetype index = 0; index < byAge.size() - kMaxEntries; ++index) {
            all.remove(byAge.at(index).second);
        }
    }
    settings_.setValue(kKey, QString::fromUtf8(QJsonDocument(all).toJson(QJsonDocument::Compact)));
}

}  // namespace halo::core
