#include "models/HomeModel.h"

#include "browse/CatalogPaging.h"
#include "browse/DetailFacts.h"

#include <QJsonArray>

#include <algorithm>
#include <cmath>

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
    const auto total = static_cast<qint64>(std::max(0.0, std::floor(seconds)));
    const qint64 hours = total / 3600;
    const QString minutes = u"%1"_s.arg(total % 3600 / 60, 2, 10, QChar(u'0'));
    const QString secs = u"%1"_s.arg(total % 60, 2, 10, QChar(u'0'));
    return hours > 0 ? u"%1:%2:%3"_s.arg(hours).arg(minutes, secs) : minutes + u':' + secs;
}

QString stillKey(const QString& type, const QString& metaId, const QString& videoId) {
    return type + u':' + metaId + u':' + videoId;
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
    const auto watch = [this](const auto* source, auto signal) {
        connect(source, signal, this, &HomeModel::scheduleRebuild);
    };
    watch(&data_.library, &core::LibraryRepository::changed);
    watch(&data_.watchStates, &core::WatchStateRepository::changed);
    watch(&data_.addons, &core::AddonRepository::changed);
    watch(&data_.catalogs, &core::CatalogCache::changed);
    watch(&data_.settings, &core::SyncedSettings::changed);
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
    rebuildTimer_.start();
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
    data_.metas.get(type, metaId, [this, key, videoId](core::Result<QJsonObject> answer) {
        if (!answer) {
            // Asked again on the next visit.
            stillsAsked_.remove(key);
            return;
        }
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
        stills_.insert(key, still);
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
    core::HaloClient* const client = data_.client();
    if (client == nullptr || asking_.contains(key)) {
        return;
    }
    asking_.insert(key);
    static_cast<void>(client->getNextEpisode(
        {request.type, request.metaId, request.videoId, {}, {}},
        [this, key](core::Result<QJsonObject> answer) {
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

void HomeModel::rebuild() {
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
            if (const auto still = stills_.constFind(key); still != stills_.constEnd()) {
                item.insert(u"still"_s, *still);
            } else {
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

    // Catalog shelves, in add-on order, and the carousel's pool.
    const QString language = data_.settings.value().value(u"catalogLanguage"_s).toString();
    QList<core::BrowsableCatalog> catalogs = core::browsableCatalogs(data_.addons.effective());
    if (catalogs.size() > kMaxShelves) {
        catalogs.resize(kMaxShelves);
    }
    QJsonArray pool;
    bool allAnswered = true;
    bool anyPending = false;
    for (const core::BrowsableCatalog& catalog : catalogs) {
        core::CatalogRequest request{catalog.addonId, catalog.catalog.value(u"type"_s).toString(),
                                     catalog.catalog.value(u"id"_s).toString(),
                                     core::catalogExtra(catalog.catalog, language)};
        const std::optional<QJsonArray> metas = data_.catalogs.cached(request);
        if (!metas.has_value()) {
            if (!data_.catalogs.failed(request) && !data_.catalogs.pending(request)) {
                data_.catalogs.get(request, [](core::Result<QJsonArray>) {});
            }
            if (!data_.catalogs.failed(request)) {
                allAnswered = false;
                anyPending = true;
                const core::ShelfLabels labels = core::catalogShelfLabels(
                    catalog.catalog.value(u"name"_s).toString(), request.type, catalog.addonName);
                rows.append({u"catalog"_s, labels.title, labels.source, {}, true, {}, {}});
            }
            continue;
        }
        for (const QJsonValue& meta : *metas) {
            pool.append(meta);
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

    // The carousel is shown only once its pick can no longer change: every
    // catalog has answered, or the ones that have already yield five titles
    // with backdrops, which no later catalog can displace.
    QVariantList featured;
    const std::vector<int> picks = core::selectFeatured(filter, pool, kFeaturedCount);
    bool allBackdrops = picks.size() == static_cast<std::size_t>(kFeaturedCount);
    for (const int index : picks) {
        const QJsonObject meta = pool.at(index).toObject();
        allBackdrops = allBackdrops && !meta.value(u"background"_s).toString().isEmpty();
        featured.append(meta.toVariantMap());
    }
    const bool settled = allAnswered || allBackdrops;

    beginResetModel();
    rows_ = std::move(rows);
    endResetModel();
    featured_ = settled ? featured : QVariantList();
    featuredSettled_ = settled;
    emit featuredChanged();

    const bool nowLoading = !data_.addons.loaded() || anyPending;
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
