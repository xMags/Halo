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
    // A share (`\\host\...`, `//host/...`) is never one, even inside a root.
    const bool share = text.startsWith(u"\\\\"_s) || text.startsWith(u"//"_s);
    if (share || !QDir::isAbsolutePath(text) || !QFileInfo(text).isFile()) {
        return PlayableSource::Refused;
    }
    return downloads::isContained(text, resolvedRoots) ? PlayableSource::Saved
                                                       : PlayableSource::Refused;
}

}  // namespace halo::core
