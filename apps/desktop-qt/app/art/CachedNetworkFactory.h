#pragma once

#include <QQmlNetworkAccessManagerFactory>
#include <QString>

namespace halo::app {

/// Gives Qt Quick's image loading a disk cache, so posters and backdrops seen
/// before come back without the network and survive a restart. The cache is
/// bounded and lives in the application's cache folder; entries follow the
/// server's own cache headers. Qt asks for one manager per loading thread.
class CachedNetworkFactory final : public QQmlNetworkAccessManagerFactory {
public:
    /// The most the cache keeps on disk.
    static constexpr qint64 kMaximumBytes = 256LL * 1024 * 1024;

    explicit CachedNetworkFactory(QString directory);

    QNetworkAccessManager* create(QObject* parent) override;

private:
    QString directory_;
};

}  // namespace halo::app
