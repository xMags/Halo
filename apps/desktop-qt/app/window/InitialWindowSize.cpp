#include "window/InitialWindowSize.h"

#include <algorithm>

namespace halo::app {

QSize initialWindowSize(QSize saved, QSize available) {
    QSize size = saved.isEmpty() ? kDefaultWindowSize : saved;
    if (!available.isEmpty()) {
        size = size.boundedTo(available);
    }
    return size.expandedTo(kMinimumWindowSize);
}

}  // namespace halo::app
