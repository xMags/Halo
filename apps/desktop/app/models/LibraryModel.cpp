#include "models/LibraryModel.h"

#include "browse/HomeRows.h"

#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>

#include <algorithm>

namespace halo::app {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

QString typeFilter(int filter) {
    switch (filter) {
    case LibraryModel::Movies:
        return u"movie"_s;
    case LibraryModel::Series:
        return u"series"_s;
    default:
        return {};
    }
}

}  // namespace

LibraryModel::LibraryModel(AppData& data, QObject* parent) : QObject(parent), data_(data) {
    rebuildTimer_.setSingleShot(true);
    rebuildTimer_.setInterval(0);
    connect(&rebuildTimer_, &QTimer::timeout, this, &LibraryModel::rebuild);
    connect(&data_.library, &core::LibraryRepository::changed, this,
            &LibraryModel::scheduleRebuild);
    connect(&data_.watchStates, &core::WatchStateRepository::changed, this,
            &LibraryModel::scheduleRebuild);
    scheduleRebuild();
}

void LibraryModel::setFilter(int filter) {
    if (filter_ == filter) {
        return;
    }
    filter_ = filter;
    emit filterChanged();
    scheduleRebuild();
}

void LibraryModel::setSort(int sort) {
    if (sort_ == sort) {
        return;
    }
    sort_ = sort;
    emit sortChanged();
    scheduleRebuild();
}

void LibraryModel::refresh() {
    data_.library.refresh();
    data_.watchStates.refresh();
}

bool LibraryModel::contains(const QVariantMap& meta) const {
    return data_.library.contains(core::LibraryRepository::itemId(meta.value(u"type"_s).toString(),
                                                                  meta.value(u"id"_s).toString()));
}

void LibraryModel::toggle(const QVariantMap& meta) {
    const QString itemId = core::LibraryRepository::itemId(meta.value(u"type"_s).toString(),
                                                           meta.value(u"id"_s).toString());
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (data_.library.contains(itemId)) {
        data_.library.remove(itemId, now);
        return;
    }
    data_.library.upsert(
        {core::LibraryRepository::itemFromMeta(QJsonObject::fromVariantMap(meta), now)});
}

void LibraryModel::scheduleRebuild() {
    rebuildTimer_.start();
}

void LibraryModel::rebuild() {
    const QList<core::LibraryItem> active = data_.library.visible();
    int movies = 0;
    int series = 0;
    for (const core::LibraryItem& item : active) {
        movies += item.type == u"movie"_s ? 1 : 0;
        series += item.type == u"series"_s ? 1 : 0;
    }
    counts_ = {
        {u"all"_s, static_cast<int>(active.size())}, {u"movie"_s, movies}, {u"series"_s, series}};

    // Newest addition first, as the shared builder orders it.
    const QJsonArray built = core::buildLibraryRow(data_.library.all(), typeFilter(filter_));
    QList<QJsonObject> rows;
    rows.reserve(built.size());
    for (const QJsonValue& value : built) {
        rows.append(value.toObject());
    }
    if (sort_ == TitleAZ) {
        std::ranges::stable_sort(rows, [](const QJsonObject& a, const QJsonObject& b) {
            return QString::localeAwareCompare(a.value(u"name"_s).toString(),
                                               b.value(u"name"_s).toString()) < 0;
        });
    } else if (sort_ == RecentlyWatched) {
        // The latest watch activity per title; titles never played go last,
        // keeping their order.
        QHash<QString, qint64> lastWatched;
        for (const core::WatchState& state : data_.watchStates.all()) {
            lastWatched[state.itemId] =
                std::max(lastWatched.value(state.itemId, 0), state.updatedAt);
        }
        const auto key = [&lastWatched](const QJsonObject& meta) {
            return lastWatched.value(
                meta.value(u"type"_s).toString() + u':' + meta.value(u"id"_s).toString(), 0);
        };
        std::ranges::stable_sort(
            rows, [&key](const QJsonObject& a, const QJsonObject& b) { return key(a) > key(b); });
    }
    items_.clear();
    items_.reserve(rows.size());
    for (const QJsonObject& row : rows) {
        QVariantMap item = row.toVariantMap();
        item.insert(u"metaLine"_s, row.value(u"releaseInfo"_s).toString());
        items_.append(item);
    }

    loading_ = !data_.library.loaded();
    if (loading_) {
        note_.clear();
    } else if (active.isEmpty()) {
        note_ = tr("Nothing saved yet. Open a title and use its star button to keep it here.");
    } else if (items_.isEmpty()) {
        note_ =
            filter_ == Movies ? tr("No movies in your library.") : tr("No series in your library.");
    } else {
        note_.clear();
    }
    emit itemsChanged();
}

}  // namespace halo::app
