#include "models/NextEpisode.h"

#include "api/Bounded.h"
#include "browse/DetailFacts.h"
#include "browse/HomeRows.h"

#include <QJsonObject>

#include <utility>

namespace halo::app {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

std::optional<int> numberOf(const QJsonValue& value) {
    return value.isDouble() ? core::boundedCast<int>(value.toDouble()) : std::nullopt;
}

}  // namespace

NextEpisode::NextEpisode(AppData& data, PlaybackSession& playback, SourcesModel& sources,
                         mpv::MpvPlayer& player, SavedSource savedSource, QObject* parent)
    : QObject(parent),
      data_(data),
      playback_(playback),
      sources_(sources),
      savedSource_(std::move(savedSource)) {
    countdown_.setInterval(1000);
    connect(&countdown_, &QTimer::timeout, this, &NextEpisode::tick);
    connect(&player, &mpv::MpvPlayer::endReached, this, &NextEpisode::onEnded);
    connect(&player, &mpv::MpvPlayer::endLeft, this, &NextEpisode::onEndLeft);
    connect(&playback_, &PlaybackSession::changed, this, &NextEpisode::onPlaybackChanged);
    connect(&sources_, &SourcesModel::changed, this, &NextEpisode::onSourcesChanged);
}

QString NextEpisode::tag() const {
    return core::episodeLabel(next_.value(u"episodeLabel"_s).toString());
}

QString NextEpisode::title() const {
    const QString name = next_.value(u"title"_s).toString();
    return name == next_.value(u"episodeLabel"_s).toString() ? QString() : name;
}

void NextEpisode::clear() {
    countdown_.stop();
    const bool had = !next_.isEmpty() || counting_ || !notice_.isEmpty();
    next_.clear();
    notice_.clear();
    held_ = false;
    countsDownNext_ = false;
    ended_ = false;
    thumbnail_.clear();
    counting_ = false;
    secondsLeft_ = kCountdownSeconds;
    if (had) {
        emit changed();
    }
}

void NextEpisode::onPlaybackChanged() {
    if (!playback_.active()) {
        askedFor_.clear();
        awaited_.clear();
        if (call_) {
            call_->cancel();
            call_.reset();
        }
        ++generation_;
        clear();
        return;
    }
    const QVariantMap subject = playback_.subject();
    const QString videoId = subject.value(u"videoId"_s).toString();
    if (videoId == askedFor_) {
        return;
    }
    askedFor_ = videoId;
    endedWaiting_ = false;
    clear();
    if (subject.value(u"type"_s).toString() == u"series"_s && !videoId.isEmpty()) {
        ask(subject);
    }
}

void NextEpisode::ask(const QVariantMap& subject) {
    core::Backend* const client = data_.backend();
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
            next_ = next;
            held_ = answer->value(u"notice"_s).isObject();
            thumbnail_ = video.value(u"thumbnail"_s).toString();
            emit changed();
            if (endedWaiting_) {
                endedWaiting_ = false;
                onEnded();
            }
        });
}

void NextEpisode::onEnded() {
    if (!playback_.active() || counting_) {
        return;
    }
    ended_ = true;
    // Autoplay is on unless the account turned it off.
    if (!data_.settings.value().value(u"autoplayNextEpisode"_s).toBool(true)) {
        return;
    }
    if (next_.isEmpty()) {
        // Asked again: the first answer may have been lost on the way.
        const QVariantMap subject = playback_.subject();
        if (subject.value(u"type"_s).toString() == u"series"_s) {
            endedWaiting_ = true;
            ask(subject);
        }
        return;
    }
    // A download plays whatever the server says about streams.
    if (held_ && savedNext().isEmpty()) {
        // Another add-on may still have it, or a new day have begun.
        countsDownNext_ = true;
        awaitSources();
        return;
    }
    startCountdown();
}

void NextEpisode::startCountdown() {
    counting_ = true;
    secondsLeft_ = kCountdownSeconds;
    countdown_.start();
    emit changed();
}

void NextEpisode::onEndLeft() {
    ended_ = false;
    if (!notice_.isEmpty()) {
        notice_.clear();
        emit changed();
    }
    countsDownNext_ = false;
    // An answer still on its way must not start the countdown either, nor
    // sources still loading for a countdown that already ran out switch over.
    endedWaiting_ = false;
    awaited_.clear();
    cancel();
}

void NextEpisode::tick() {
    secondsLeft_ = std::max(0, secondsLeft_ - 1);
    emit changed();
    if (secondsLeft_ == 0) {
        playNow();
    }
}

void NextEpisode::cancel() {
    if (!counting_) {
        return;
    }
    countdown_.stop();
    counting_ = false;
    secondsLeft_ = kCountdownSeconds;
    emit changed();
}

void NextEpisode::playNow() {
    countdown_.stop();
    if (next_.isEmpty() || !playback_.active()) {
        return;
    }
    if (counting_) {
        counting_ = false;
        emit changed();
    }
    countsDownNext_ = false;
    if (const QVariantMap saved = savedNext(); !saved.isEmpty()) {
        // A copy: starting stops this episode first, which clears `next_`.
        const QVariantMap subject = next_;
        playback_.start(subject, saved);
        return;
    }
    awaitSources();
}

QVariantMap NextEpisode::savedNext() const {
    return savedSource_ ? savedSource_(next_.value(u"videoId"_s).toString()) : QVariantMap();
}

void NextEpisode::awaitSources() {
    awaited_ = next_;
    sources_.load(next_);
}

void NextEpisode::onSourcesChanged() {
    if (awaited_.isEmpty() || sources_.loading() ||
        sources_.subject().value(u"videoId"_s) != awaited_.value(u"videoId"_s)) {
        return;
    }
    const QVariantMap subject = awaited_;
    const bool countsDown = std::exchange(countsDownNext_, false);
    awaited_.clear();
    if (!playback_.active()) {
        return;
    }
    if (sources_.blocked()) {
        // A card would stand in the way of the episode still playing.
        if (!ended_) {
            emit heldBack(sources_.notice());
            return;
        }
        notice_ = sources_.notice();
        emit changed();
        return;
    }
    if (countsDown) {
        startCountdown();
        return;
    }
    const QVariantList entries = sources_.entries();
    if (entries.isEmpty()) {
        emit sourcesNeeded(subject);
        return;
    }
    playback_.start(subject, entries.first().toMap());
}

}  // namespace halo::app
