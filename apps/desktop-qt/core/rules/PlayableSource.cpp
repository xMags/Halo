#include "rules/PlayableSource.h"

#include "downloads/Containment.h"

#include <QDir>
#include <QFileInfo>
#include <QUrl>

namespace halo::core {

namespace {
using Qt::Literals::StringLiterals::operator""_s;
}  // namespace

PlayableSource classifyPlayableSource(const QString& source, const QStringList& resolvedRoots) {
    const QString text = source.trimmed();
    if (text.isEmpty()) {
        return PlayableSource::Refused;
    }
    const QUrl url(text, QUrl::StrictMode);
    const QString scheme = url.scheme().toLower();
    if (url.isValid() && (scheme == u"http"_s || scheme == u"https"_s) && !url.host().isEmpty()) {
        return PlayableSource::Web;
    }
    // A saved file is a plain absolute path the download engine handed out.
    // The folders are matched by name first, without touching the disk: even
    // asking whether a file exists on a share (`\\host\...`) sends the
    // Windows sign-in to that host. A share is allowed only inside a download
    // folder the person chose on it.
    if (!QDir::isAbsolutePath(text) || !downloads::isWithinApprovedRoot(text, resolvedRoots)) {
        return PlayableSource::Refused;
    }
    return QFileInfo(text).isFile() && downloads::isContained(text, resolvedRoots)
               ? PlayableSource::Saved
               : PlayableSource::Refused;
}

}  // namespace halo::core
