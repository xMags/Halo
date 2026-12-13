#include "art/CachedNetworkFactory.h"

#include <QNetworkAccessManager>
#include <QNetworkDiskCache>

#include <utility>

namespace halo::app {

CachedNetworkFactory::CachedNetworkFactory(QString directory) : directory_(std::move(directory)) {}

QNetworkAccessManager* CachedNetworkFactory::create(QObject* parent) {
    auto* const manager =
        new QNetworkAccessManager(parent);               // NOLINT(cppcoreguidelines-owning-memory)
    auto* const cache = new QNetworkDiskCache(manager);  // NOLINT(cppcoreguidelines-owning-memory)
    cache->setCacheDirectory(directory_);
    cache->setMaximumCacheSize(kMaximumBytes);
    manager->setCache(cache);
    return manager;
}

}  // namespace halo::app
