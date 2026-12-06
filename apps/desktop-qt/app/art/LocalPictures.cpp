#include "art/LocalPictures.h"

#include "downloads/Containment.h"

#include <QDir>

#include <utility>

namespace halo::app {

namespace {
using Qt::Literals::StringLiterals::operator""_s;
}  // namespace

LocalPictures::LocalPictures(Folders folders) : folders_(std::move(folders)) {}

bool LocalPictures::allows(const QUrl& url) const {
    if (!url.isLocalFile() || !folders_) {
        return false;
    }
    // `file://host/share/x` reads as `//host/share/x`: a share, in the
    // spelling the folder rules know.
    const QString path = QDir::toNativeSeparators(url.toLocalFile());
    if (path.isEmpty() || !QDir::isAbsolutePath(path)) {
        return false;
    }
    const QStringList folders = folders_();
    return core::downloads::isWithinApprovedRoot(path, folders) &&
           core::downloads::isContained(path, folders);
}

QUrl LocalFileInterceptor::intercept(const QUrl& url, DataType type) {
    if (type != DataType::UrlString || url.scheme().compare(u"file"_s, Qt::CaseInsensitive) != 0) {
        return url;
    }
    return pictures_.allows(url) ? url : QUrl();
}

}  // namespace halo::app
