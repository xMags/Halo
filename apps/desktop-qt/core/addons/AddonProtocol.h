#pragma once

#include <QJsonObject>
#include <QList>
#include <QPair>
#include <QString>
#include <QUrl>

namespace halo::core::addons {

/// The Stremio add-on protocol as Halo asks it on the device: add-ons are
/// plain HTTP servers and every resource is a GET answering JSON.
///
///     {transport}/manifest.json
///     {transport}/{resource}/{type}/{id}.json
///     {transport}/{resource}/{type}/{id}/{extra}.json
///
/// where {transport} is the manifest URL without `/manifest.json` and
/// {extra} is query-string encoded (`skip=100&genre=Action`).
///
/// The same rules as `packages/core/src/addon/client.ts` and `manifest.ts`.

/// The add-on's base: `/manifest.json` and a trailing slash taken off, so a
/// manifest URL and a bare base both work.
[[nodiscard]] QString transportBase(const QString& transportUrl);

/// `{transport}/manifest.json`.
[[nodiscard]] QUrl manifestUrl(const QString& transportUrl);

/// A resource's URL. `extra` keeps its order; empty leaves the part out.
[[nodiscard]] QUrl resourceUrl(const QString& transportUrl, const QString& resource,
                               const QString& type, const QString& id,
                               const QList<QPair<QString, QString>>& extra = {});

/// Whether the add-on serves `resource` for this type and, when `id` is not
/// empty, this id. `resources` mixes bare names (governed by the manifest's
/// own `types` and `idPrefixes`) and objects with their own.
[[nodiscard]] bool supportsResource(const QJsonObject& manifest, const QString& resource,
                                    const QString& type, const QString& id = {});

/// Whether a fetched manifest has what Halo depends on: a non-empty `id` and
/// `name`, a string `version`, `types` as strings, `resources` as names or
/// objects with a string `name`, and `catalogs` as objects with string
/// `type` and `id`. Loose on purpose: anything else passes untouched, so a
/// manifest that works elsewhere is not refused for fields Halo never reads.
[[nodiscard]] bool isValidManifest(const QJsonObject& manifest);

/// Whether `text` is an http(s) URL with a host, as the server's addon list
/// accepts.
[[nodiscard]] bool isHttpUrl(const QString& text);

/// The add-on's own settings page, `{transport}/configure`, when its manifest
/// says it has one (`behaviorHints.configurable`) and its address is an
/// http(s) manifest URL; empty otherwise. Built on the text, not a parsed
/// URL, so a configured address (often with `|` and keys in its path) keeps
/// its exact spelling.
[[nodiscard]] QString configureUrl(const QString& transportUrl, const QJsonObject& manifest);

/// A pasted add-on link as Halo installs it: trimmed, and an install link
/// (`stremio://host/.../manifest.json`) read as the https address it names.
[[nodiscard]] QString addonLinkFromPaste(const QString& text);

}  // namespace halo::core::addons
