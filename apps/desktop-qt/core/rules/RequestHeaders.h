#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>

namespace halo::core {

/// Request headers an add-on says its stream needs (`behaviorHints.proxyHeaders
/// .request`: a Referer, an auth header), in the shape playback uses them.
///
/// They come from an add-on, possibly through a server this app does not
/// control, so they are checked again before they reach the player: a header
/// name must be a plain token, a value must not break out of its line, and
/// headers that belong to the connection or to the player (which sends its own
/// Range for every seek) are never taken from an add-on. The same rules as
/// `requestHeaders.ts`.
[[nodiscard]] QList<QPair<QString, QString>> playbackHeaders(const QJsonObject& raw);

/// One `Name: value` line per usable header, as mpv's `http-header-fields`
/// takes them (one list item each, so a value keeps its commas).
[[nodiscard]] QStringList headerLines(const QJsonObject& raw);

/// The `Name: value` lines back as name and value pairs, for requests the app
/// makes itself (the lines are already checked).
[[nodiscard]] QList<QPair<QByteArray, QByteArray>> headersFromLines(const QStringList& lines);

}  // namespace halo::core
