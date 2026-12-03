#include "downloads/Redirect.h"

namespace halo::core::downloads {

namespace {

constexpr qsizetype kMaxLocationLength = 32'768;

int portOf(const QUrl& url) {
    if (url.port() >= 0) {
        return url.port();
    }
    return url.scheme().compare(u"https", Qt::CaseInsensitive) == 0 ? 443 : 80;
}

bool sameOrigin(const QUrl& left, const QUrl& right) {
    return left.scheme().compare(right.scheme(), Qt::CaseInsensitive) == 0 &&
           left.host().compare(right.host(), Qt::CaseInsensitive) == 0 &&
           portOf(left) == portOf(right);
}

}  // namespace

bool isRedirectStatus(int status) {
    return status == 301 || status == 302 || status == 303 || status == 307 || status == 308;
}

std::optional<RedirectTarget> nextRedirectTarget(const QUrl& current, const QString& location,
                                                 int hopsFollowed) {
    if (hopsFollowed >= kMaxRedirects || location.isEmpty() ||
        location.size() > kMaxLocationLength || location.contains(QChar(u'\0'))) {
        return std::nullopt;
    }
    const QUrl next = current.resolved(QUrl(location, QUrl::StrictMode));
    const QString scheme = next.scheme();
    if (!next.isValid() || next.host().isEmpty() || (scheme != u"http" && scheme != u"https") ||
        (current.scheme() == u"https" && scheme != u"https")) {
        return std::nullopt;
    }
    return RedirectTarget{next, sameOrigin(current, next)};
}

}  // namespace halo::core::downloads
