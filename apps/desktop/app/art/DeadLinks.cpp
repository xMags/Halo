#include "art/DeadLinks.h"

#include <QMutexLocker>

namespace halo::app {

bool DeadLinks::contains(const QString& url) const {
    const QMutexLocker lock(&mutex_);
    return links_.contains(url);
}

void DeadLinks::add(const QString& url) {
    const QMutexLocker lock(&mutex_);
    if (links_.size() >= kCapacity) {
        return;
    }
    links_.insert(url);
}

}  // namespace halo::app
