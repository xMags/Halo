#include "models/HomeModel.h"

#include "api/Bounded.h"
#include "browse/CatalogPaging.h"
#include "art/ArtworkUrl.h"
#include "browse/DetailFacts.h"

#include <QJsonArray>
#include <QUrl>

#include <algorithm>
#include <cmath>
#include <utility>

namespace halo::app {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

QVariantMap itemOf(const QJsonObject& meta, const QString& metaLine = {}) {
    QVariantMap item = meta.toVariantMap();
    item.insert(u"metaLine"_s,
                metaLine.isEmpty() ? meta.value(u"releaseInfo"_s).toString() : metaLine);
    return item;
}

QString requestKey(const core::ContinueNextRequest& request) {
    return request.type + u'\n' + request.metaId + u'\n' + request.videoId;
}

/// `mm:ss`, or `h:mm:ss` from an hour, as the Tauri app's `formatClock`.
QString clockOf(double seconds) {
    const qint64 total = core::boundedCast<qint64>(std::max(0.0, std::floor(seconds))).value_or(0);
    const qint64 hours = total / 3600;
    const QString minutes = u"%1"_s.arg(total % 3600 / 60, 2, 10, QChar(u'0'));
    const QString secs = u"%1"_s.arg(total % 60, 2, 10, QChar(u'0'));
    return hours > 0 ? u"%1:%2:%3"_s.arg(hours).arg(minutes, secs) : minutes + u':' + secs;
}

QString stillKey(const QString& type, const QString& metaId, const QString& videoId) {
    return type + u':' + metaId + u':' + videoId;
}

/// A meta's logo when it is a web address (a meta is untrusted), else
/// Stremio's for its IMDb id, which may have none; empty for no logo.
QString logoOf(const QJsonObject& meta, const QString& metaId) {
    const QUrl logo(meta.value(u"logo"_s).toString());
    if (logo.isValid() && (logo.scheme() == u"https"_s || logo.scheme() == u"http"_s)) {
        return core::logoArtworkUrl(logo.toString());
    }
    const QString byId = core::metahubLogoUrl(metaId);
    if (!byId.isEmpty()) {
        return byId;
    }
    // A TMDB add-on's title (`tmdb:…`) names its IMDb id alongside.
    return core::metahubLogoUrl(meta.value(u"imdb_id"_s).toString());
}

core::CatalogRequest requestFor(const core::BrowsableCatalog& catalog, const QString& language) {
    return {catalog.addonId, catalog.catalog.value(u"type"_s).toString(),
            catalog.catalog.value(u"id"_s).toString(), core::catalogExtra(catalog.catalog, language)};
}

QVariantMap cardOf(const core::ContinueCard& card) {
    const bool next = card.kind == core::ContinueCard::Kind::Next;
    QVariantMap item{{u"id"_s, card.metaId},
                     // `S02E04`, `MOVIE` or `SERIES`, as the Tauri card prints it.
                     {u"tag"_s, core::videoIdTag(card.videoId, card.metaId)},
                     // `27:00 LEFT`, or `UP NEXT` for the next episode.
                     {u"left"_s, next ? u"UP NEXT"_s
                                      : clockOf(card.durationSec - card.positionSec) + u" LEFT"_s},
                     {u"type"_s, card.type},
                     {u"name"_s, card.name},
                     {u"videoId"_s, card.videoId},
                     {u"itemId"_s, card.itemId},
                     {u"promoted"_s, card.kind == core::ContinueCard::Kind::Next},
                     {u"positionSec"_s, card.positionSec},
                     {u"durationSec"_s, card.durationSec}};
    if (card.poster.has_value()) {
        item.insert(u"poster"_s, *card.poster);
    }
    return item;
}

}  // namespace

HomeModel::HomeModel(AppData& data, QObject* parent) : QAbstractListModel(parent), data_(data) {
    rebuildTimer_.setSingleShot(true);
    rebuildTimer_.setInterval(0);
    connect(&rebuildTimer_, &QTimer::timeout, this, &HomeModel::rebuild);
    localWait_.setSingleShot(true);
    localWait_.setInterval(kLocalWaitMilliseconds);
    connect(&localWait_, &QTimer::timeout, this, [this] {
        waitedForLocal_ = true;
        scheduleRebuild();
    });
    const auto watch = [this](const auto* source, auto signal) {
        connect(source, signal, this, &HomeModel::scheduleRebuild);
    };
    watch(&data_.library, &core::LibraryRepository::changed);
    watch(&data_.watchStates, &core::WatchStateRepository::changed);
    watch(&data_.addons, &core::AddonRepository::changed);
    watch(&data_.catalogs, &core::CatalogCache::changed);
    watch(&data_.settings, &core::SyncedSettings::changed);
    connect(&data_, &AppData::accountEnding, this, &HomeModel::forgetAccount);
    scheduleRebuild();
}

void HomeModel::forgetAccount() {
    ++generation_;
    waitedForLocal_ = false;
    localWait_.stop();
    nextEpisodes_.clear();
    asking_.clear();
    stills_.clear();
    stillsAsked_.clear();
    stillsFailed_.clear();
    featuredLogos_.clear();
    featuredLogosAsked_.clear();
    publish({});
    if (!featured_.isEmpty() || featuredSettled_) {
        featured_.clear();
        featuredSettled_ = false;
        emit featuredChanged();
    }
    if (!loading_) {
        loading_ = true;
        emit loadingChanged();
    }
    scheduleRebuild();
}

int HomeModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : static_cast<int>(rows_.size());
}

QVariant HomeModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= rows_.size()) {
        return {};
    }
    const Row& row = rows_.at(index.row());
    switch (role) {
    case KindRole:
        return row.kind;
    case TitleRole:
        return row.title;
    case SourceRole:
        return row.source;
    case ItemsRole:
        return row.items;
    case PendingRole:
        return row.pending;
    case AllRole:
        return row.all;
    case MoreRole:
        return row.more;
    default:
        break;
    }
    return {};
}

QHash<int, QByteArray> HomeModel::roleNames() const {
    return {{KindRole, "kind"},   {TitleRole, "title"},     {SourceRole, "source"},
            {ItemsRole, "items"}, {PendingRole, "pending"}, {AllRole, "all"},
            {MoreRole, "more"}};
}

void HomeModel::setFilter(int filter) {
    if (filter_ == filter) {
        return;
    }
    filter_ = filter;
    emit filterChanged();
    scheduleRebuild();
}

core::HomeFilter HomeModel::homeFilter() const {
    switch (filter_) {
    case Movies:
        return core::HomeFilter::Movie;
    case Series:
        return core::HomeFilter::Series;
    default:
        break;
    }
    return core::HomeFilter::All;
}

void HomeModel::scheduleRebuild() {
    if (held_) {
        stale_ = true;
        return;
    }
    rebuildTimer_.start();
}

void HomeModel::setHeld(bool held) {
    if (held_ == held) {
        return;
    }
    held_ = held;
    if (held_) {
        // A rebuild already queued waits too.
        if (rebuildTimer_.isActive()) {
            rebuildTimer_.stop();
            stale_ = true;
        }
        return;
    }
    if (std::exchange(stale_, false)) {
        scheduleRebuild();
    }
}

void HomeModel::refresh() {
    scheduleRebuild();
}

QVariantMap HomeModel::playSubject(const QVariantMap& meta) const {
    const QJsonObject preview = QJsonObject::fromVariantMap(meta);
    const QString type = preview.value(u"type"_s).toString();
    if (type == u"series"_s || !core::playableFromPreview(preview)) {
        return {};
    }
    const QString id = preview.value(u"id"_s).toString();
    QVariantMap subject{{u"type"_s, type},
                        {u"videoId"_s, core::movieVideoId(preview)},
                        {u"itemId"_s, type + u':' + id},
                        {u"metaId"_s, id},
                        {u"title"_s, preview.value(u"name"_s).toString()},
                        {u"showName"_s, preview.value(u"name"_s).toString()}};
    if (const QString poster = preview.value(u"poster"_s).toString(); !poster.isEmpty()) {
        subject.insert(u"poster"_s, poster);
    }
    return subject;
}

void HomeModel::askForStill(const QString& type, const QString& metaId, const QString& videoId) {
    const QString key = stillKey(type, metaId, videoId);
    if (stillsAsked_.contains(key)) {
        return;
    }
    stillsAsked_.insert(key);
    data_.metas.get(type, metaId, [this, key, metaId, videoId,
                                   generation = generation_](core::Result<QJsonObject> answer) {
        if (generation != generation_) {
            return;
        }
        if (!answer && answer.error().kind == core::ErrorKind::Cancelled) {
            // The cache was reset (the account changed): asked again when
            // the rows are built next, as if never asked.
            stillsAsked_.remove(key);
            scheduleRebuild();
            return;
        }
        if (!answer) {
            // Asked again on the next visit; the card settles on its poster
            // meanwhile rather than waiting.
            stillsAsked_.remove(key);
            if (!stillsFailed_.contains(key)) {
                stillsFailed_.insert(key);
                scheduleRebuild();
            }
            return;
        }
        stillsFailed_.remove(key);
        // `GET /meta` answers `{ meta: { ... } }`.
        const QJsonObject meta = answer->value(u"meta"_s).toObject();
        QString still;
        for (const QJsonValue& value : meta.value(u"videos"_s).toArray()) {
            const QJsonObject video = value.toObject();
            if (video.value(u"id"_s).toString() == videoId) {
                still = video.value(u"thumbnail"_s).toString();
                break;
            }
        }
        if (still.isEmpty()) {
            still = meta.value(u"background"_s).toString();
        }
        // Without a logo the card shows the still alone.
        stills_.insert(key, {still, logoOf(meta, metaId)});
        scheduleRebuild();
    });
}

std::optional<QJsonArray> HomeModel::titlesOf(const core::CatalogRequest& request, bool& waiting) {
    std::optional<QJsonArray> titles = data_.catalogs.cached(request);
    if (titles.has_value() || data_.catalogs.failed(request)) {
        return titles;
    }
    if (!data_.catalogs.pending(request)) {
        data_.catalogs.get(request, [](core::Result<QJsonArray>) {});
    }
    waiting = true;
    return std::nullopt;
}

void HomeModel::askForFeaturedLogo(const QString& type, const QString& metaId) {
    const QString key = type + u':' + metaId;
    if (featuredLogosAsked_.contains(key)) {
        return;
    }
    featuredLogosAsked_.insert(key);
    data_.metas.get(type, metaId, [this, key, metaId,
                                   generation = generation_](core::Result<QJsonObject> answer) {
        if (generation != generation_) {
            return;
        }
        if (!answer && answer.error().kind == core::ErrorKind::Cancelled) {
            // The cache was reset (the account changed): asked again when
            // the carousel is picked next.
            featuredLogosAsked_.remove(key);
            scheduleRebuild();
            return;
        }
        // A failed read settles on Stremio's logo for an IMDb title, else
        // the name, rather than holding the carousel back.
        const QJsonObject meta =
            answer ? answer->value(u"meta"_s).toObject() : QJsonObject();
        featuredLogos_.insert(key, logoOf(meta, metaId));
        scheduleRebuild();
    });
}

core::NextEpisodeLookup HomeModel::lookupFor(const core::ContinueNextRequest& request) {
    return nextEpisodes_.value(requestKey(request));
}

// A finished episode's successor comes from the server's `/next-episode`
// (metadata only). An answer is kept for the session, since an episode's
// successor does not change under the viewer; a failed one stays unknown and
// is asked again on the next visit.
void HomeModel::askForNext(const core::ContinueNextRequest& request) {
    const QString key = requestKey(request);
    core::Backend* const client = data_.backend();
    if (client == nullptr || asking_.contains(key)) {
        return;
    }
    asking_.insert(key);
    static_cast<void>(client->getNextEpisode(
        {request.type, request.metaId, request.videoId, {}, {}},
        [this, key, generation = generation_](core::Result<QJsonObject> answer) {
            if (generation != generation_) {
                return;
            }
            asking_.remove(key);
            if (!answer) {
                return;
            }
            const QString next = answer->value(u"video"_s).toObject().value(u"id"_s).toString();
            nextEpisodes_.insert(
                key, next.isEmpty()
                         ? core::NextEpisodeLookup{core::NextEpisodeLookup::State::None, {}}
                         : core::NextEpisodeLookup{core::NextEpisodeLookup::State::Resolved, next});
            scheduleRebuild();
        }));
}

namespace {

/// What matches a row across rebuilds; `occurrence` tells apart rows that
/// would otherwise share it.
QString rowKey(const QString& kind, const QString& title, const QString& source, int occurrence) {
    return kind + u'' + title + u'' + source + u'' + QString::number(occurrence);
}

}  // namespace

void HomeModel::publish(QList<Row> rows) {
    const auto keysOf = [](const QList<Row>& list) {
        QStringList keys;
        QHash<QString, int> seen;
        keys.reserve(list.size());
        for (const Row& row : list) {
            const QString base = row.kind + u'' + row.title + u'' + row.source;
            keys.append(rowKey(row.kind, row.title, row.source, seen[base]++));
        }
        return keys;
    };
    const QStringList wanted = keysOf(rows);
    QStringList current = keysOf(rows_);

    // Rows that are gone, from the end so the indexes ahead stay valid.
    const QSet<QString> wantedSet(wanted.cbegin(), wanted.cend());
    for (qsizetype i = current.size() - 1; i >= 0; --i) {
        if (!wantedSet.contains(current.at(i))) {
            beginRemoveRows({}, static_cast<int>(i), static_cast<int>(i));
            rows_.removeAt(i);
            current.removeAt(i);
            endRemoveRows();
        }
    }

    for (qsizetype i = 0; i < wanted.size(); ++i) {
        const qsizetype at = current.indexOf(wanted.at(i), i);
        if (at < 0) {
            beginInsertRows({}, static_cast<int>(i), static_cast<int>(i));
            rows_.insert(i, rows.at(i));
            current.insert(i, wanted.at(i));
            endInsertRows();
            continue;
        }
        if (at != i) {
            beginMoveRows({}, static_cast<int>(at), static_cast<int>(at), {}, static_cast<int>(i));
            rows_.move(at, i);
            current.move(at, i);
            endMoveRows();
        }
        // Only what changed is announced, so a shelf whose titles are the
        // same keeps its cards.
        Row& row = rows_[i];
        const Row& next = rows.at(i);
        QList<int> roles;
        if (row.items != next.items) {
            roles.append(ItemsRole);
        }
        if (row.pending != next.pending) {
            roles.append(PendingRole);
        }
        if (row.all != next.all) {
            roles.append(AllRole);
        }
        if (row.more != next.more) {
            roles.append(MoreRole);
        }
        if (roles.isEmpty()) {
            continue;
        }
        row = next;
        const QModelIndex index = this->index(static_cast<int>(i));
        emit dataChanged(index, index, roles);
    }
}

void HomeModel::rebuild() {
    // Until the account's history and library are in, Home shows its
    // skeleton only: shelves built before them would be pushed down when
    // "Continue watching" and the rest arrive above.
    if ((!data_.watchStates.loaded() || !data_.library.loaded()) && !waitedForLocal_) {
        if (!localWait_.isActive()) {
            localWait_.start();
        }
        if (!loading_) {
            loading_ = true;
            emit loadingChanged();
        }
        return;
    }
    const QList<core::WatchState>& states = data_.watchStates.all();
    const QList<core::LibraryItem>& library = data_.library.all();
    const core::HomeFilter filter = homeFilter();
    QList<Row> rows;

    // Continue watching stays unfiltered: an in-progress title matters
    // whichever browse filter is showing.
    const core::ContinueShelf shelf = core::buildContinueShelf(
        states, library, [this](const core::ContinueNextRequest& r) { return lookupFor(r); });
    for (const core::ContinueNextRequest& request : shelf.requests) {
        askForNext(request);
    }
    QSet<QString> onContinue;
    if (!shelf.cards.isEmpty()) {
        Row row{u"continue"_s,
                tr("Continue watching"),
                tr("%1 IN PROGRESS").arg(shelf.cards.size()),
                {},
                false,
                {},
                {}};
        for (const core::ContinueCard& card : shelf.cards) {
            QVariantMap item = cardOf(card);
            const QString key = stillKey(card.type, card.metaId, card.videoId);
            // Whether the card's picture is decided: until it is, the card
            // waits rather than showing the poster and then the still.
            if (const auto art = stills_.constFind(key); art != stills_.constEnd()) {
                item.insert(u"still"_s, art->still);
                item.insert(u"logo"_s, art->logo);
                item.insert(u"stillKnown"_s, true);
            } else {
                item.insert(u"stillKnown"_s, stillsFailed_.contains(key));
                askForStill(card.type, card.metaId, card.videoId);
            }
            row.items.append(item);
            onContinue.insert(card.itemId);
        }
        rows.append(row);
    }

    const QJsonArray recent = core::buildRecentlyWatchedRow(states, library, onContinue, filter);
    if (!recent.isEmpty()) {
        Row row{u"recent"_s, tr("Recently watched"), {}, {}, false, {}, {}};
        for (const QJsonValue& meta : recent) {
            row.items.append(itemOf(meta.toObject()));
        }
        rows.append(row);
    }

    // The library row's count is the whole library; the filter only narrows
    // the posters it shows.
    const QJsonArray libraryAll = core::buildLibraryRow(library, {});
    QVariantList libraryShown;
    for (const QJsonValue& value : libraryAll) {
        const QJsonObject meta = value.toObject();
        if (core::matchesHomeFilter(filter, meta.value(u"type"_s).toString())) {
            libraryShown.append(itemOf(meta));
        }
    }
    if (!libraryShown.isEmpty()) {
        rows.append({u"library"_s,
                     tr("My library"),
                     tr("SYNCED · %1").arg(libraryAll.size()),
                     libraryShown,
                     false,
                     {},
                     {}});
    }

    // Catalog shelves, in add-on order.
    const QString language = data_.settings.value().value(u"catalogLanguage"_s).toString();
    QList<core::BrowsableCatalog> catalogs = core::browsableCatalogs(data_.addons.effective());
    if (catalogs.size() > kMaxShelves) {
        catalogs.resize(kMaxShelves);
    }
    bool anyPending = false;
    for (const core::BrowsableCatalog& catalog : catalogs) {
        const core::CatalogRequest request = requestFor(catalog, language);
        bool waiting = false;
        const std::optional<QJsonArray> metas = titlesOf(request, waiting);
        if (!metas.has_value()) {
            if (waiting) {
                anyPending = true;
                const core::ShelfLabels labels = core::catalogShelfLabels(
                    catalog.catalog.value(u"name"_s).toString(), request.type, catalog.addonName);
                rows.append({u"catalog"_s, labels.title, labels.source, {}, true, {}, {}});
            }
            continue;
        }
        QVariantList items;
        QVariantList all;
        for (const QJsonValue& value : *metas) {
            const QJsonObject meta = value.toObject();
            if (core::matchesHomeFilter(filter, meta.value(u"type"_s).toString())) {
                all.append(itemOf(meta));
                if (items.size() < kShelfLimit) {
                    items.append(itemOf(meta));
                }
            }
        }
        // A catalog that errored, came back empty, or holds nothing the
        // filter keeps does not earn a shelf.
        if (items.isEmpty()) {
            continue;
        }
        const core::ShelfLabels labels = core::catalogShelfLabels(
            catalog.catalog.value(u"name"_s).toString(), request.type, catalog.addonName);
        Row shelfRow{u"catalog"_s, labels.title, labels.source, items, false, all, {}};
        if (core::supportsSkip(catalog.catalog)) {
            QVariantMap extra;
            for (auto it = request.extra.cbegin(); it != request.extra.cend(); ++it) {
                extra.insert(it.key(), it.value());
            }
            shelfRow.more = {{u"addonId"_s, request.addonId},
                             {u"type"_s, request.type},
                             {u"id"_s, request.id},
                             {u"extra"_s, extra},
                             {u"firstPage"_s, metas->toVariantList()},
                             {u"filter"_s, filter_}};
        }
        rows.append(shelfRow);
    }

    // The carousel's pool, whatever add-on leads the shelves and however many
    // stand in front of it.
    QJsonArray pool;
    bool featuredPending = false;
    for (const core::BrowsableCatalog& catalog : core::browsableCatalogs(data_.addons.featured())) {
        const std::optional<QJsonArray> metas =
            titlesOf(requestFor(catalog, language), featuredPending);
        for (const QJsonValue& meta : metas.value_or(QJsonArray())) {
            pool.append(meta);
        }
    }

    // The carousel is shown only once its pick can no longer change: every
    // Cinemeta catalog has answered, or the ones that have already yield five titles
    // with backdrops, which no later catalog can displace. It then waits for
    // the logos its catalog entries lack, read from each title's meta, so a
    // slide never swaps its name for a logo while it shows.
    const std::vector<int> picks = core::selectFeatured(filter, pool, kFeaturedCount);
    bool allBackdrops = picks.size() == static_cast<std::size_t>(kFeaturedCount);
    for (const int index : picks) {
        allBackdrops = allBackdrops &&
                       !pool.at(index).toObject().value(u"background"_s).toString().isEmpty();
    }
    const bool picked = !featuredPending || allBackdrops;
    QVariantList featured;
    bool logosKnown = true;
    for (const int index : picks) {
        if (!picked) {
            break;
        }
        const QJsonObject meta = pool.at(index).toObject();
        QVariantMap item = meta.toVariantMap();
        const QString id = meta.value(u"id"_s).toString();
        const QString type = meta.value(u"type"_s).toString();
        const QString own = logoOf(meta, {});
        if (own.isEmpty() && !id.isEmpty() && !type.isEmpty()) {
            const auto known = featuredLogos_.constFind(type + u':' + id);
            if (known == featuredLogos_.constEnd()) {
                logosKnown = false;
                askForFeaturedLogo(type, id);
            } else {
                item.insert(u"logo"_s, *known);
            }
        } else {
            item.insert(u"logo"_s, own);
        }
        featured.append(item);
    }
    const bool settled = picked && logosKnown;

    publish(std::move(rows));
    // The carousel hears only of a real change: the same titles again would
    // replay its entrance.
    QVariantList shown = settled ? featured : QVariantList();
    if (shown != featured_ || settled != featuredSettled_) {
        featured_ = std::move(shown);
        featuredSettled_ = settled;
        emit featuredChanged();
    }

    const bool nowLoading = !data_.addons.loaded() || anyPending || featuredPending;
    QString note;
    if (data_.addons.loaded() && catalogs.isEmpty()) {
        note = tr(
            "No browsable catalogs. Add an add-on that publishes them (Cinemeta) under Settings.");
    }
    if (loading_ != nowLoading || note_ != note) {
        loading_ = nowLoading;
        note_ = note;
        emit loadingChanged();
    }
}

}  // namespace halo::app
