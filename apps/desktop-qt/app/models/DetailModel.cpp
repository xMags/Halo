#include "models/DetailModel.h"

#include "art/ArtworkUrl.h"
#include "browse/DetailFacts.h"
#include "browse/HomeRows.h"
#include "browse/SimilarTitles.h"
#include "history/HistoryRows.h"
#include "history/WatchMarks.h"

#include <QDateTime>
#include <QJsonArray>

#include <algorithm>
#include <set>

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

DetailModel::DetailModel(AppData& data, QObject* parent) : QObject(parent), data_(data) {
    connect(&data_.library, &core::LibraryRepository::changed, this, &DetailModel::rebuild);
    connect(&data_.watchStates, &core::WatchStateRepository::changed, this, &DetailModel::rebuild);
}

void DetailModel::open(const QString& type, const QString& id) {
    type_ = type;
    id_ = id;
    meta_ = {};
    haveMeta_ = false;
    seasonChosen_ = false;
    season_ = -1;
    chosenPage_ = -1;
    loading_ = true;
    error_.clear();
    similar_.clear();
    similarGenre_.clear();
    if (similarCall_) {
        similarCall_->cancel();
        similarCall_.reset();
    }
    emit similarChanged();
    const quint64 generation = ++generation_;
    rebuild();
    data_.metas.get(type, id, [this, generation](core::Result<QJsonObject> answer) {
        if (generation != generation_) {
            return;
        }
        loading_ = false;
        if (!answer) {
            error_ = answer.error().message;
        } else {
            meta_ = answer->value(u"meta"_s).toObject();
            haveMeta_ = !meta_.isEmpty();
            if (!haveMeta_) {
                error_ = tr("not found");
            }
        }
        rebuild();
        loadSimilar();
    });
}

void DetailModel::loadSimilar() {
    core::Backend* const client = data_.backend();
    QStringList genres;
    for (const QJsonValue& genre : meta_.value(u"genres"_s).toArray()) {
        genres.append(genre.toString());
    }
    if (client == nullptr || !haveMeta_ || genres.isEmpty()) {
        return;
    }
    const auto source = core::pickGenreCatalog(data_.addons.effective(), type_, genres);
    if (!source.has_value()) {
        return;
    }
    const quint64 generation = generation_;
    similarCall_ = client->getCatalog(
        source->addonId, type_, source->catalogId, {{u"genre"_s, source->genre}},
        [this, generation, genre = source->genre](core::Result<QJsonObject> answer) {
            if (generation != generation_ || !answer.has_value()) {
                return;
            }
            // A shelf never draws a title twice, nor the page's own title.
            QSet<QString> seen{type_ + u':' + id_};
            QVariantList titles;
            for (const QJsonValue& value : answer->value(u"metas"_s).toArray()) {
                const QJsonObject meta = value.toObject();
                const QString key =
                    meta.value(u"type"_s).toString() + u':' + meta.value(u"id"_s).toString();
                if (seen.contains(key) || titles.size() >= kSimilarLimit) {
                    continue;
                }
                seen.insert(key);
                titles.append(meta.toVariantMap());
            }
            similar_ = titles;
            similarGenre_ = titles.isEmpty() ? QString() : genre;
            emit similarChanged();
        });
}

void DetailModel::showSeason(int season) {
    seasonChosen_ = true;
    season_ = season;
    // A new season starts on its own first page, or the one in progress.
    chosenPage_ = -1;
    rebuild();
}

void DetailModel::showEpisodePage(int page) {
    chosenPage_ = std::max(0, page);
    rebuild();
}

core::WatchMarkTarget DetailModel::markTarget(const QString& videoId) const {
    core::WatchMarkTarget target;
    target.videoId = videoId;
    target.itemId = core::LibraryRepository::itemId(type_, id_);
    // The show's name for an episode, the title for a film.
    target.name = meta_.value(u"name"_s).toString();
    const QString poster = meta_.value(u"poster"_s).toString();
    if (!poster.isEmpty()) {
        target.poster = poster;
    }
    return target;
}

std::optional<double> DetailModel::runtimeSeconds(const QString& videoId) const {
    // An episode's own runtime when the add-on gives one, else the title's.
    for (const QJsonValue& value : meta_.value(u"videos"_s).toArray()) {
        const QJsonObject video = value.toObject();
        if (video.value(u"id"_s).toString() == videoId && video.value(u"runtime"_s).isString()) {
            if (const auto minutes = core::runtimeMinutes(video.value(u"runtime"_s).toString())) {
                return *minutes * 60.0;
            }
        }
    }
    if (const auto minutes = core::runtimeMinutes(meta_.value(u"runtime"_s).toString())) {
        return *minutes * 60.0;
    }
    return std::nullopt;
}

void DetailModel::markWatched(const QString& videoId) {
    if (!haveMeta_) {
        return;
    }
    std::optional<core::WatchState> existing = data_.watchStates.forVideo(videoId);
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    data_.reportWatchStates(
        {core::watchedRow(markTarget(videoId), existing, runtimeSeconds(videoId), now)});
}

void DetailModel::markUnwatched(const QString& videoId) {
    if (!haveMeta_) {
        return;
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    data_.reportWatchStates(
        {core::unwatchedRow(markTarget(videoId), data_.watchStates.forVideo(videoId), now)});
}

void DetailModel::markEarlierWatched(const QString& videoId) {
    if (!haveMeta_) {
        return;
    }
    QList<QJsonObject> videos;
    QJsonObject chosen;
    for (const QJsonValue& value : meta_.value(u"videos"_s).toArray()) {
        videos.append(value.toObject());
        if (value.toObject().value(u"id"_s).toString() == videoId) {
            chosen = value.toObject();
        }
    }
    QList<core::WatchMarkTarget> targets;
    QHash<QString, core::WatchState> existing;
    for (const QJsonObject& video : core::earlierEpisodes(videos, chosen)) {
        const QString id = video.value(u"id"_s).toString();
        targets.append(markTarget(id));
        if (const auto state = data_.watchStates.forVideo(id)) {
            existing.insert(id, *state);
        }
    }
    if (targets.isEmpty()) {
        return;
    }
    data_.reportWatchStates(core::watchedRowsInOrder(targets, existing, runtimeSeconds(videoId),
                                                     QDateTime::currentMSecsSinceEpoch()));
}

void DetailModel::toggleLibrary() {
    if (!haveMeta_) {
        return;
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const QString itemId = core::LibraryRepository::itemId(type_, id_);
    if (data_.library.contains(itemId)) {
        data_.library.remove(itemId, now);
    } else {
        data_.library.upsert({core::LibraryRepository::itemFromMeta(meta_, now)});
    }
}

QVariantMap DetailModel::sheetSubject(const QString& videoId) const {
    const QString target = videoId.isEmpty() ? targetVideoId_ : videoId;
    QVariantMap subject{{u"type"_s, type_},
                        {u"videoId"_s, target},
                        {u"itemId"_s, core::LibraryRepository::itemId(type_, id_)},
                        {u"metaId"_s, id_},
                        {u"title"_s, text(meta_, u"name"_s)},
                        {u"showName"_s, text(meta_, u"name"_s)}};
    for (const QJsonValue& value : meta_.value(u"videos"_s).toArray()) {
        const QJsonObject video = value.toObject();
        if (text(video, u"id"_s) != target) {
            continue;
        }
        const QString name =
            !text(video, u"title"_s).isEmpty() ? text(video, u"title"_s) : text(video, u"name"_s);
        if (!name.isEmpty()) {
            subject.insert(u"title"_s, name);
        }
        if (const auto tag =
                core::episodeTag(numberOf(video, u"season"_s), numberOf(video, u"episode"_s))) {
            subject.insert(u"episodeLabel"_s, *tag);
        }
    }
    if (const QString poster = text(meta_, u"poster"_s); !poster.isEmpty()) {
        subject.insert(u"poster"_s, poster);
    }
    if (const auto minutes = core::runtimeMinutes(text(meta_, u"runtime"_s))) {
        subject.insert(u"runtimeMinutes"_s, *minutes);
    }
    return subject;
}

void DetailModel::rebuild() {
    title_.clear();
    seasons_.clear();
    episodes_.clear();
    credits_.clear();
    about_.clear();
    inLibrary_ = false;
    playLabel_.clear();
    playProgress_ = 0.0;
    playTimeLeft_.clear();
    episodesNote_.clear();
    episodePages_.clear();
    episodePage_ = 0;
    targetVideoId_.clear();
    if (!haveMeta_) {
        emit changed();
        return;
    }
    const QString itemId = core::LibraryRepository::itemId(type_, id_);
    inLibrary_ = data_.library.contains(itemId);

    const QJsonArray videos = meta_.value(u"videos"_s).toArray();
    std::set<int, std::function<bool(int, int)>> seasonSet(
        [](int a, int b) { return a == 0 ? false : (b == 0 ? true : a < b); });
    QHash<QString, QJsonObject> byId;
    for (const QJsonValue& value : videos) {
        const QJsonObject video = value.toObject();
        seasonSet.insert(numberOf(video, u"season"_s).value_or(0));
        byId.insert(text(video, u"id"_s), video);
    }
    for (const int season : seasonSet) {
        seasons_.append(season);
    }
    const bool isSeries = !videos.isEmpty();

    // The episode the viewer is actually partway through: what Resume
    // targets and which row the list highlights.
    std::optional<core::WatchState> resume;
    std::optional<core::WatchState> latest;
    for (const core::WatchState& state : data_.watchStates.all()) {
        if (state.itemId != itemId) {
            continue;
        }
        const bool listed = byId.isEmpty() || byId.contains(state.videoId);
        if (!state.watched && state.durationSec > 0 && listed &&
            (!resume.has_value() || state.updatedAt > resume->updatedAt)) {
            resume = state;
        }
        if (byId.contains(state.videoId) && !state.removedAt.has_value() &&
            (state.watched || state.positionSec > 0) &&
            (!latest.has_value() || state.updatedAt > latest->updatedAt)) {
            latest = state;
        }
    }
    // Open on the season of the most recently watched episode, not season 1.
    if (!seasonChosen_) {
        season_ = latest.has_value()
                      ? numberOf(byId.value(latest->videoId), u"season"_s).value_or(0)
                      : (seasonSet.empty() ? 0 : *seasonSet.begin());
    }
    QList<QJsonObject> inSeason;
    for (const QJsonValue& value : videos) {
        if (numberOf(value.toObject(), u"season"_s).value_or(0) == season_) {
            inSeason.append(value.toObject());
        }
    }
    std::ranges::stable_sort(inSeason, [](const QJsonObject& a, const QJsonObject& b) {
        return numberOf(a, u"episode"_s).value_or(0) < numberOf(b, u"episode"_s).value_or(0);
    });
    // A long season is shown a page at a time, opening on the page with the
    // episode in progress.
    QJsonArray seasonVideos;
    for (const QJsonObject& video : inSeason) {
        seasonVideos.append(video);
    }
    const QList<core::EpisodePage> pages = core::episodePages(seasonVideos);
    const int pageCount = static_cast<int>(pages.size());
    episodePage_ = chosenPage_ >= 0
                       ? std::min(chosenPage_, std::max(0, pageCount - 1))
                       : core::pageContaining(pages, resume ? resume->videoId : QString());
    if (pageCount > 1) {
        for (const core::EpisodePage& page : pages) {
            episodePages_.append(page.label);
        }
    }
    const int count = static_cast<int>(inSeason.size());
    QStringList note{count == 1 ? tr("1 episode") : tr("%1 episodes").arg(count)};
    if (!inSeason.isEmpty()) {
        if (const QString year = core::airYear(text(inSeason.first(), u"released"_s));
            !year.isEmpty()) {
            note.append(year);
        }
    }
    episodesNote_ = note.join(u" · "_s);
    const QString runtimeText = text(meta_, u"runtime"_s);
    const QJsonArray shownVideos =
        pages.isEmpty() ? QJsonArray() : pages.value(episodePage_).episodes;
    for (const QJsonValue& shownValue : shownVideos) {
        const QJsonObject video = shownValue.toObject();
        const QString videoId = text(video, u"id"_s);
        std::optional<core::WatchState> state;
        for (const core::WatchState& candidate : data_.watchStates.all()) {
            if (candidate.itemId == itemId && candidate.videoId == videoId) {
                state = candidate;
            }
        }
        const QString name =
            !text(video, u"title"_s).isEmpty() ? text(video, u"title"_s) : text(video, u"name"_s);
        episodes_.append(QVariantMap{
            {u"id"_s, videoId},
            {u"number"_s, numberOf(video, u"episode"_s).value_or(0)},
            {u"title"_s, name},
            {u"tag"_s, core::episodeLabel(core::episodeTag(numberOf(video, u"season"_s),
                                                           numberOf(video, u"episode"_s))
                                              .value_or(QString()))},
            {u"thumbnail"_s, text(video, u"thumbnail"_s)},
            {u"overview"_s, text(video, u"overview"_s)},
            {u"released"_s,
             core::formatReleaseDate(text(video, u"released"_s)).value_or(QString())},
            {u"watched"_s, state.has_value() && core::isFinishedWatchState(*state)},
            {u"progress"_s,
             state.has_value() && state->durationSec > 0 && !core::isFinishedWatchState(*state)
                 ? state->positionSec / state->durationSec
                 : 0.0},
            {u"current"_s, resume.has_value() && resume->videoId == videoId},
            // The thumbnail's bar: full once watched, as the Tauri row draws it.
            {u"fraction"_s, !state.has_value() || state->durationSec <= 0
                                ? 0.0
                                : (state->watched ? 1.0
                                                  : std::min(1.0, state->positionSec /
                                                                      state->durationSec))},
            {u"airDate"_s, core::formatAirDate(text(video, u"released"_s))},
            // Time left while under way, else the title's runtime.
            {u"length"_s, state.has_value() && state->durationSec > 0 && !state->watched
                              ? core::formatTimeLeft(state->positionSec, state->durationSec)
                              : runtimeText},
        });
    }

    // The main button: resume what is under way, else the season's first
    // episode, else the film itself.
    QJsonObject targetVideo;
    if (resume.has_value() && byId.contains(resume->videoId)) {
        targetVideo = byId.value(resume->videoId);
    } else if (isSeries && !inSeason.isEmpty()) {
        targetVideo = inSeason.first();
    }
    targetVideoId_ = targetVideo.isEmpty() ? core::movieVideoId(meta_) : text(targetVideo, u"id"_s);
    const auto tag = targetVideo.isEmpty() ? std::nullopt
                                           : core::episodeTag(numberOf(targetVideo, u"season"_s),
                                                              numberOf(targetVideo, u"episode"_s));
    playLabel_ = (resume.has_value() ? tr("Resume") : tr("Play")) +
                 (tag ? u' ' + core::episodeLabel(*tag) : QString());
    playProgress_ = resume.has_value() && resume->durationSec > 0
                        ? std::min(1.0, resume->positionSec / resume->durationSec)
                        : 0.0;
    if (resume.has_value() && resume->durationSec > 0) {
        playTimeLeft_ = core::formatTimeLeft(resume->positionSec, resume->durationSec);
    }

    const int numberedSeasons =
        static_cast<int>(std::ranges::count_if(seasonSet, [](int s) { return s != 0; }));
    QStringList facts;
    if (const QString year = text(meta_, u"releaseInfo"_s); !year.isEmpty()) {
        facts.append(year);
    }
    if (numberedSeasons > 0) {
        facts.append(numberedSeasons == 1 ? tr("1 season") : tr("%1 seasons").arg(numberedSeasons));
    } else if (const auto runtime = core::formatRuntime(text(meta_, u"runtime"_s))) {
        facts.append(*runtime);
    }
    QStringList genres;
    for (const QJsonValue& genre : meta_.value(u"genres"_s).toArray()) {
        genres.append(genre.toString());
    }
    if (!genres.isEmpty()) {
        facts.append(genres.mid(0, 3).join(u", "_s));
    }
    title_ = {
        {u"name"_s, text(meta_, u"name"_s)},
        {u"logo"_s, core::logoArtworkUrl(text(meta_, u"logo"_s))},
        {u"background"_s, !text(meta_, u"background"_s).isEmpty() ? text(meta_, u"background"_s)
                                                                  : text(meta_, u"poster"_s)},
        {u"poster"_s, text(meta_, u"poster"_s)},
        {u"description"_s, text(meta_, u"description"_s)},
        {u"facts"_s, facts},
        {u"ageRating"_s, text(meta_, u"ageRating"_s)},
        {u"imdbRating"_s, text(meta_, u"imdbRating"_s)},
        {u"trailer"_s, core::trailerUrl(meta_).value_or(QString())},
        {u"isSeries"_s, isSeries},
        {u"type"_s, type_},
        {u"id"_s, id_}};
    for (const core::Credit& credit : core::creditsOf(meta_)) {
        credits_.append(QVariantMap{{u"name"_s, credit.name},
                                    {u"role"_s, credit.role.value_or(QString())},
                                    {u"photo"_s, credit.photo.value_or(QString())},
                                    {u"tmdbId"_s, credit.tmdbId.value_or(0)}});
    }
    for (const auto& [label, value] : core::aboutRows(meta_)) {
        about_.append(QVariantMap{{u"label"_s, label}, {u"value"_s, value}});
    }
    emit changed();
}

}  // namespace halo::app
