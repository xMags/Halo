#include "links/HaloLink.h"

#include <QRegularExpression>
#include <QStringList>
#include <QUrl>
#include <QUrlQuery>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

/// A title's or a video's id: `tt0111161`, `tt0944947:1:2`, `kitsu:1:2`.
bool isMediaId(const QString& id) {
    static const QRegularExpression valid(u"\\A[A-Za-z0-9][A-Za-z0-9:._-]{0,127}\\z"_s);
    return valid.match(id).hasMatch();
}

/// Long enough that it cannot be mistaken for another part of an address.
bool isFileId(const QString& id) {
    static const QRegularExpression valid(u"\\A[A-Za-z0-9_-]{8,64}\\z"_s);
    return valid.match(id).hasMatch();
}

std::optional<HaloLink::Action> readAction(const QString& name) {
    if (name == u"open") {
        return HaloLink::Action::Open;
    }
    if (name == u"play") {
        return HaloLink::Action::Play;
    }
    return std::nullopt;
}

/// The video and the file a `play` link names. False when they do not make
/// sense together with its title.
bool readVideo(const QUrl& url, HaloLink& link) {
    const QUrlQuery query(url);
    link.videoId = query.queryItemValue(u"video"_s, QUrl::FullyDecoded);
    if (link.videoId.isEmpty() && link.type == u"movie") {
        link.videoId = link.metaId;
    }
    link.fileId = query.queryItemValue(u"file"_s, QUrl::FullyDecoded);
    return isMediaId(link.videoId) && (link.fileId.isEmpty() || isFileId(link.fileId));
}

}  // namespace

std::optional<HaloLink> readHaloLink(const QString& text) {
    if (text.size() > kLongestHaloLink) {
        return std::nullopt;
    }
    const QUrl url(text, QUrl::StrictMode);
    if (!url.isValid() || url.scheme() != u"halo") {
        return std::nullopt;
    }

    const std::optional<HaloLink::Action> action = readAction(url.host());
    const QStringList parts = url.path(QUrl::FullyDecoded).split(u'/', Qt::SkipEmptyParts);
    if (!action || parts.size() != 2) {
        return std::nullopt;
    }

    HaloLink link{
        .action = *action, .type = parts[0], .metaId = parts[1], .videoId = {}, .fileId = {}};
    const bool knownType = link.type == u"movie" || link.type == u"series";
    if (!knownType || !isMediaId(link.metaId)) {
        return std::nullopt;
    }
    if (link.action == HaloLink::Action::Play && !readVideo(url, link)) {
        return std::nullopt;
    }
    return link;
}

bool servesFile(const QString& sourceUrl, const QString& fileId) {
    return !fileId.isEmpty() && QUrl(sourceUrl).path().split(u'/').contains(fileId);
}

}  // namespace halo::core
