#pragma once

#include <QMutex>
#include <QSet>
#include <QString>

namespace halo::app {

/// Picture addresses that failed for good this session: the server said the
/// picture is not there (404, 410), or what came back was not a picture.
/// Add-ons hand out such links often enough to matter, and a card scrolled
/// back into view would otherwise ask for its dead link again before trying
/// its fallback. Failures that may pass (a timeout, no network) are never
/// added. At most `kCapacity` addresses are kept; past that, new ones are
/// simply asked for again. Thread-safe: image loading runs off the GUI thread.
class DeadLinks final {
public:
    static constexpr qsizetype kCapacity = 4096;

    [[nodiscard]] bool contains(const QString& url) const;
    void add(const QString& url);

private:
    mutable QMutex mutex_;
    QSet<QString> links_;
};

}  // namespace halo::app
