#include "models/CatalogPager.h"

#include "browse/CatalogPaging.h"
#include "browse/HomeRows.h"

namespace halo::app {

namespace {
using Qt::Literals::StringLiterals::operator""_s;
}

CatalogPager::CatalogPager(AppData& data, QObject* parent) : QObject(parent), data_(data) {}

void CatalogPager::start(const QVariantMap& screen) {
    ++generation_;
    items_.clear();
    shown_ = {};
    received_ = {};
    loading_ = false;
    for (const QVariant& entry : screen.value(u"items"_s).toList()) {
        const QVariantMap item = entry.toMap();
        items_.append(item.value(u"meta"_s));
        shown_.append(QJsonObject::fromVariantMap(item.value(u"meta"_s).toMap()));
    }
    const QVariantMap more = screen.value(u"more"_s).toMap();
    hasMore_ = !more.isEmpty();
    if (hasMore_) {
        addonId_ = more.value(u"addonId"_s).toString();
        type_ = more.value(u"type"_s).toString();
        id_ = more.value(u"id"_s).toString();
        filter_ = more.value(u"filter"_s).toInt();
        extra_.clear();
        const QVariantMap extra = more.value(u"extra"_s).toMap();
        for (auto it = extra.cbegin(); it != extra.cend(); ++it) {
            extra_.insert(it.key(), it.value().toString());
        }
        received_ = QJsonArray::fromVariantList(more.value(u"firstPage"_s).toList());
    }
    emit changed();
}

void CatalogPager::loadMore() {
    if (!hasMore_ || loading_) {
        return;
    }
    loading_ = true;
    emit changed();
    const quint64 generation = generation_;
    data_.catalogs.page(
        {addonId_, type_, id_, extra_}, received_.size(),
        [this, generation](core::Result<QJsonArray> page) {
            if (generation != generation_) {
                return;
            }
            loading_ = false;
            if (!page) {
                // Left to try again at the next scroll to the end.
                emit changed();
                return;
            }
            hasMore_ = core::hasMorePages(received_, *page);
            const core::HomeFilter filter = filter_ == 1   ? core::HomeFilter::Movie
                                            : filter_ == 2 ? core::HomeFilter::Series
                                                           : core::HomeFilter::All;
            const QJsonArray added =
                core::newTitles(shown_, *page, [filter](const QJsonObject& meta) {
                    return core::matchesHomeFilter(filter, meta.value(u"type"_s).toString());
                });
            for (const QJsonValue& value : *page) {
                received_.append(value);
            }
            for (const QJsonValue& value : added) {
                shown_.append(value);
                items_.append(value.toObject().toVariantMap());
            }
            emit changed();
        });
}

}  // namespace halo::app
