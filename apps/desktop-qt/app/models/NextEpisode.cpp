#include "models/NextEpisode.h"

#include "browse/DetailFacts.h"
#include "browse/HomeRows.h"

#include <QJsonObject>

namespace halo::app {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

std::optional<int> numberOf(const QJsonValue& value) {
    return value.isDouble() ? std::optional(static_cast<int>(value.toDouble())) : std::nullopt;
}

}  // namespace

NextEpisode::NextEpisode(AppData& data, PlaybackSession& playback, SourcesModel& sources,
                         mpv::MpvPlayer& player, QObject* parent)
    : QObject(parent), data_(data), playback_(playback), sources_(sources) {
    connect(&player, &mpv::MpvPlayer::endReached, this, &NextEpisode::onEnded);
    connect(&sources_, &SourcesModel::changed, this, &NextEpisode::onSourcesChanged);
}

void NextEpisode::onEnded() {
    awaited_.clear();
    if (!playback_.active()) {
        return;
    }
    const QVariantMap subject = playback_.subject();
    if (subject.value(u"type"_s).toString() != u"series"_s) {
        return;
    }
    // Autoplay is on unless the account turned it off.
    if (!data_.settings.value().value(u"autoplayNextEpisode"_s).toBool(true)) {
        return;
    }
    core::HaloClient* const client = data_.client();
    if (client == nullptr) {
        return;
    }
    const QString itemId = subject.value(u"itemId"_s).toString();
    QString metaId = subject.value(u"metaId"_s).toString();
    if (metaId.isEmpty()) {
        metaId = core::itemMetaId(itemId);
    }
    const quint64 generation = ++generation_;
    core::NextEpisodeQuery query;
    query.type = u"series"_s;
    query.metaId = metaId;
    query.videoId = subject.value(u"videoId"_s).toString();
    call_ = client->getNextEpisode(
        query, [this, generation, subject](core::Result<QJsonObject> answer) {
            if (generation != generation_ || !answer.has_value()) {
                return;
            }
            const QJsonObject video = answer->value(u"video"_s).toObject();
            const QString id = video.value(u"id"_s).toString();
            // The viewer may have left, or chosen something else, by now.
            if (id.isEmpty() || !playback_.active() ||
                playback_.subject().value(u"videoId"_s) != subject.value(u"videoId"_s)) {
                return;
            }
            QVariantMap next = subject;
            next.insert(u"videoId"_s, id);
            const QString name = video.value(u"name"_s).toString().isEmpty()
                                     ? video.value(u"title"_s).toString()
                                     : video.value(u"name"_s).toString();
            const std::optional<QString> tag = core::episodeTag(
                numberOf(video.value(u"season"_s)), numberOf(video.value(u"episode"_s)));
            next.insert(u"title"_s, name.isEmpty() ? tag.value_or(id) : name);
            if (tag.has_value()) {
                next.insert(u"episodeLabel"_s, *tag);
            } else {
                next.remove(u"episodeLabel"_s);
            }
            load(next);
        });
}

void NextEpisode::load(const QVariantMap& subject) {
    awaited_ = subject;
    sources_.load(subject);
}

void NextEpisode::onSourcesChanged() {
    if (awaited_.isEmpty() || sources_.loading() ||
        sources_.subject().value(u"videoId"_s) != awaited_.value(u"videoId"_s)) {
        return;
    }
    const QVariantMap subject = awaited_;
    awaited_.clear();
    const QVariantList entries = sources_.entries();
    if (entries.isEmpty() || !playback_.active()) {
        return;
    }
    playback_.start(subject, entries.first().toMap());
}

}  // namespace halo::app
