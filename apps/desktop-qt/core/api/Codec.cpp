#include "api/Codec.h"

#include "api/Json.h"

#include <utility>

namespace halo::core {

namespace {

using json::booleanOr;
using json::missingField;
using json::optionalInteger;
using json::optionalNumber;
using json::optionalString;

template <typename T, typename Reader>
Result<QList<T>> readList(const QJsonArray& array, Reader reader) {
    QList<T> items;
    items.reserve(array.size());
    for (const QJsonValue& value : array) {
        auto item = reader(value);
        if (!item) {
            return std::unexpected(std::move(item.error()));
        }
        items.append(std::move(*item));
    }
    return items;
}

}  // namespace

Result<AuthConfig> readAuthConfig(const QJsonObject& object) {
    const std::optional<QString> mode = optionalString(object, QStringLiteral("mode"));
    if (!mode.has_value() || mode->isEmpty()) {
        return std::unexpected(missingField(QStringLiteral("auth config"), QStringLiteral("mode")));
    }
    AuthConfig config;
    config.mode = *mode;
    config.raw = object;
    config.issuer = optionalString(object, QStringLiteral("issuer")).value_or(QString());
    config.clientId = optionalString(object, QStringLiteral("clientId")).value_or(QString());
    config.deviceSignIn = booleanOr(object, QStringLiteral("deviceSignIn"), false);
    for (const QJsonValue& scope : object.value(QStringLiteral("scopes")).toArray()) {
        if (scope.isString()) {
            config.scopes.append(scope.toString());
        }
    }
    return config;
}

Result<LocalSessionToken> readLocalSessionToken(const QJsonObject& object) {
    const std::optional<QString> token = optionalString(object, QStringLiteral("token"));
    if (!token.has_value() || token->isEmpty()) {
        return std::unexpected(missingField(QStringLiteral("session"), QStringLiteral("token")));
    }
    const std::optional<qint64> expiresAt = optionalInteger(object, QStringLiteral("expiresAt"));
    if (!expiresAt.has_value()) {
        return std::unexpected(
            missingField(QStringLiteral("session"), QStringLiteral("expiresAt")));
    }
    return LocalSessionToken{*token, *expiresAt};
}

Result<Me> readMe(const QJsonObject& object) {
    const std::optional<QString> id = optionalString(object, QStringLiteral("id"));
    if (!id.has_value() || id->isEmpty()) {
        return std::unexpected(missingField(QStringLiteral("account"), QStringLiteral("id")));
    }
    const std::optional<QString> username = optionalString(object, QStringLiteral("username"));
    if (!username.has_value()) {
        return std::unexpected(missingField(QStringLiteral("account"), QStringLiteral("username")));
    }
    Me me;
    me.id = *id;
    me.username = *username;
    me.isAdmin = booleanOr(object, QStringLiteral("isAdmin"), false);
    me.createdAt = optionalInteger(object, QStringLiteral("createdAt")).value_or(0);
    me.plan = optionalString(object, QStringLiteral("plan"));
    me.avatarVersion = optionalString(object, QStringLiteral("avatarVersion"));
    return me;
}

Result<AddonEntry> readAddonEntry(const QJsonValue& value) {
    const QJsonObject object = value.toObject();
    const std::optional<QString> id = optionalString(object, QStringLiteral("id"));
    if (!id.has_value() || id->isEmpty()) {
        return std::unexpected(missingField(QStringLiteral("add-on"), QStringLiteral("id")));
    }
    if (!object.value(QStringLiteral("manifest")).isObject()) {
        return std::unexpected(missingField(QStringLiteral("add-on"), QStringLiteral("manifest")));
    }
    AddonEntry entry;
    entry.id = *id;
    entry.transportUrl = optionalString(object, QStringLiteral("transportUrl"));
    entry.manifest = object.value(QStringLiteral("manifest")).toObject();
    entry.position =
        static_cast<int>(optionalInteger(object, QStringLiteral("position")).value_or(0));
    entry.hideCatalogs = booleanOr(object, QStringLiteral("hideCatalogs"), false);
    entry.providedGlobally = booleanOr(object, QStringLiteral("providedGlobally"), false);
    return entry;
}

Result<QList<AddonEntry>> readAddonEntries(const QJsonArray& array) {
    return readList<AddonEntry>(array, readAddonEntry);
}

Result<AddonsResponse> readAddons(const QJsonObject& object) {
    auto global = readAddonEntries(object.value(QStringLiteral("global")).toArray());
    if (!global) {
        return std::unexpected(std::move(global.error()));
    }
    auto user = readAddonEntries(object.value(QStringLiteral("user")).toArray());
    if (!user) {
        return std::unexpected(std::move(user.error()));
    }
    return AddonsResponse{std::move(*global), std::move(*user)};
}

Result<LibraryItem> readLibraryItem(const QJsonValue& value) {
    const QJsonObject object = value.toObject();
    const std::optional<QString> id = optionalString(object, QStringLiteral("id"));
    if (!id.has_value() || id->isEmpty()) {
        return std::unexpected(missingField(QStringLiteral("library item"), QStringLiteral("id")));
    }
    const std::optional<QString> type = optionalString(object, QStringLiteral("type"));
    if (!type.has_value()) {
        return std::unexpected(
            missingField(QStringLiteral("library item"), QStringLiteral("type")));
    }
    LibraryItem item;
    item.id = *id;
    item.type = *type;
    item.name = optionalString(object, QStringLiteral("name")).value_or(QString());
    item.poster = optionalString(object, QStringLiteral("poster"));
    item.addedAt = optionalInteger(object, QStringLiteral("addedAt")).value_or(0);
    item.removedAt = optionalInteger(object, QStringLiteral("removedAt"));
    item.updatedAt = optionalInteger(object, QStringLiteral("updatedAt")).value_or(0);
    return item;
}

Result<QList<LibraryItem>> readLibrary(const QJsonArray& array) {
    return readList<LibraryItem>(array, readLibraryItem);
}

QJsonObject writeLibraryItem(const LibraryItem& item) {
    QJsonObject object{
        {QStringLiteral("id"), item.id},
        {QStringLiteral("type"), item.type},
        {QStringLiteral("name"), item.name},
        {QStringLiteral("addedAt"), static_cast<double>(item.addedAt)},
        {QStringLiteral("updatedAt"), static_cast<double>(item.updatedAt)},
    };
    if (item.poster.has_value()) {
        object.insert(QStringLiteral("poster"), *item.poster);
    }
    if (item.removedAt.has_value()) {
        object.insert(QStringLiteral("removedAt"), static_cast<double>(*item.removedAt));
    }
    return object;
}

Result<WatchState> readWatchState(const QJsonValue& value) {
    const QJsonObject object = value.toObject();
    const std::optional<QString> videoId = optionalString(object, QStringLiteral("videoId"));
    if (!videoId.has_value() || videoId->isEmpty()) {
        return std::unexpected(
            missingField(QStringLiteral("watch state"), QStringLiteral("videoId")));
    }
    const std::optional<QString> itemId = optionalString(object, QStringLiteral("itemId"));
    if (!itemId.has_value()) {
        return std::unexpected(
            missingField(QStringLiteral("watch state"), QStringLiteral("itemId")));
    }
    WatchState state;
    state.videoId = *videoId;
    state.itemId = *itemId;
    state.positionSec = optionalNumber(object, QStringLiteral("positionSec")).value_or(0.0);
    state.durationSec = optionalNumber(object, QStringLiteral("durationSec")).value_or(0.0);
    state.watched = booleanOr(object, QStringLiteral("watched"), false);
    state.name = optionalString(object, QStringLiteral("name"));
    state.poster = optionalString(object, QStringLiteral("poster"));
    state.removedAt = optionalInteger(object, QStringLiteral("removedAt"));
    state.updatedAt = optionalInteger(object, QStringLiteral("updatedAt")).value_or(0);
    return state;
}

Result<QList<WatchState>> readWatchStates(const QJsonArray& array) {
    return readList<WatchState>(array, readWatchState);
}

QJsonObject writeWatchState(const WatchState& state) {
    QJsonObject object{
        {QStringLiteral("videoId"), state.videoId},
        {QStringLiteral("itemId"), state.itemId},
        {QStringLiteral("positionSec"), state.positionSec},
        {QStringLiteral("durationSec"), state.durationSec},
        {QStringLiteral("watched"), state.watched},
        {QStringLiteral("updatedAt"), static_cast<double>(state.updatedAt)},
    };
    if (state.name.has_value()) {
        object.insert(QStringLiteral("name"), *state.name);
    }
    if (state.poster.has_value()) {
        object.insert(QStringLiteral("poster"), *state.poster);
    }
    if (state.removedAt.has_value()) {
        object.insert(QStringLiteral("removedAt"), static_cast<double>(*state.removedAt));
    }
    return object;
}

Result<SettingsPayload> readSettings(const QJsonObject& object) {
    const std::optional<qint64> updatedAt = optionalInteger(object, QStringLiteral("updatedAt"));
    if (!updatedAt.has_value()) {
        return std::unexpected(
            missingField(QStringLiteral("settings"), QStringLiteral("updatedAt")));
    }
    return SettingsPayload{object.value(QStringLiteral("value")).toObject(), *updatedAt};
}

}  // namespace halo::core
