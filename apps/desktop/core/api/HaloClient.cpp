#include "api/HaloClient.h"

#include "api/Codec.h"
#include "api/Json.h"
#include "rules/ActionEntries.h"
#include "rules/Ranking.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QTimeZone>
#include <QTimer>
#include <QUrl>

#include <cmath>
#include <utility>
#include <variant>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

/// The largest whole number a JSON number carries exactly.
constexpr qint64 kMaxSafeInteger = 9007199254740991;

constexpr int kForbidden = 403;

/// A call that never leaves the building: the error is delivered from the
/// event loop, as every answer is, and cancelling it does nothing.
class SettledCall final : public HttpCall {
public:
    void cancel() override {}
};

template <typename T>
Call failLater(Error error, Reply<T> reply) {
    QTimer::singleShot(0, [error = std::move(error), reply = std::move(reply)]() mutable {
        reply(std::unexpected(std::move(error)));
    });
    return std::make_shared<SettledCall>();
}

Error refusal(const QString& message) {
    return Error{ErrorKind::ServerStatus, message, 400};
}

/// The server's sentence when an account's plan refuses something; screens
/// print these messages as they are.
std::optional<QString> planRefusalText(const QByteArray& body) {
    const QJsonDocument document = QJsonDocument::fromJson(body);
    if (!document.isObject()) {
        return std::nullopt;
    }
    const QJsonObject object = document.object();
    const std::optional<QString> code = json::optionalString(object, u"code"_s);
    if (code != u"plan_required"_s && code != u"plan_limit_reached"_s) {
        return std::nullopt;
    }
    const std::optional<QString> text = json::optionalString(object, u"error"_s);
    if (!text.has_value() || text->isEmpty()) {
        return std::nullopt;
    }
    return text;
}

/// Whether a refusal says why in a form the pages draw (`notice`).
bool carriesNotice(const QByteArray& body) {
    const QJsonObject object = QJsonDocument::fromJson(body).object();
    return readPlaybackNotice(object.value(u"notice"_s)).has_value();
}

/// A refused stream list, as the pages read one: no sources, and why.
QJsonObject noStreamsBecause(const QJsonObject& refusal) {
    return {{u"results"_s, QJsonArray()},
            {u"errors"_s, QJsonArray()},
            {u"notice"_s, refusal.value(u"notice"_s)}};
}

QByteArray encode(const QString& text) {
    return QUrl::toPercentEncoding(text);
}

/// `path?key=value&...`, every part percent-encoded.
class Query {
public:
    Query& add(const QString& key, const QString& value) {
        if (!text_.isEmpty()) {
            text_ += '&';
        }
        text_ += encode(key) + '=' + encode(value);
        return *this;
    }

    [[nodiscard]] QByteArray text() const { return text_; }

private:
    QByteArray text_;
};

/// Where the viewer is, so a server's "today" is theirs.
void addTimeZone(Query& query) {
    query.add(u"tz"_s, QString::fromLatin1(QTimeZone::systemTimeZoneId()));
}

bool isPlainId(const QString& text, int maximum) {
    static const QRegularExpression pattern(u"^[A-Za-z0-9_-]+\\z"_s);
    return !text.isEmpty() && text.size() <= maximum && pattern.match(text).hasMatch();
}

bool isMagnetId(const QString& id) {
    constexpr int kMaxId = 64;
    return id.startsWith(u"mg_"_s) && isPlainId(id.mid(3), kMaxId);
}

QJsonArray stringArray(const QStringList& values) {
    QJsonArray array;
    for (const QString& value : values) {
        array.append(value);
    }
    return array;
}

/// The same filter the TypeScript client applies to a catalog, since the
/// server may be one that passes add-on actions through.
QJsonObject withoutActionEntries(QJsonObject catalog) {
    QJsonArray kept;
    for (const QJsonValue& value : catalog.value(u"metas"_s).toArray()) {
        const QJsonObject meta = value.toObject();
        const std::optional<QString> id = json::optionalString(meta, u"id"_s);
        if (id.has_value() && isActionEntry(*id, json::optionalString(meta, u"name"_s))) {
            continue;
        }
        kept.append(value);
    }
    catalog.insert(u"metas"_s, kept);
    return catalog;
}

bool streamActs(const QJsonObject& stream) {
    return isActionStream(
        json::optionalString(stream, u"url"_s), json::optionalString(stream, u"name"_s),
        json::optionalString(stream, u"title"_s), json::optionalString(stream, u"description"_s));
}

/// Drops the streams that would act, and the add-ons left with none.
QJsonObject withoutActionStreams(QJsonObject answer) {
    QJsonArray groups;
    for (const QJsonValue& groupValue : answer.value(u"results"_s).toArray()) {
        QJsonObject group = groupValue.toObject();
        QJsonArray kept;
        for (const QJsonValue& stream : group.value(u"streams"_s).toArray()) {
            if (!streamActs(stream.toObject())) {
                kept.append(stream);
            }
        }
        if (kept.isEmpty()) {
            continue;
        }
        group.insert(u"streams"_s, kept);
        groups.append(group);
    }
    answer.insert(u"results"_s, groups);
    return answer;
}

QJsonObject withoutActionNextStream(QJsonObject answer) {
    const QJsonValue stream = answer.value(u"stream"_s);
    if (stream.isObject() && streamActs(stream.toObject())) {
        answer.insert(u"stream"_s, QJsonValue::Null);
    }
    return answer;
}

}  // namespace

/// The state every call keeps alive until it has answered, so a client
/// dropped mid-request leaves nothing dangling.
namespace detail {
struct ClientShared {
    QString baseUrl;
    std::shared_ptr<HttpTransport> transport;
    std::shared_ptr<TokenProvider> tokens;
    std::function<void()> onUnauthorized;
};
}  // namespace detail

namespace {

/// One request across its token fetch, its send and its single retry. The
/// handle the caller gets cancels whichever stage is running.
class ClientCall final : public HttpCall, public std::enable_shared_from_this<ClientCall> {
public:
    void cancel() override {
        cancelled = true;
        if (inner != nullptr) {
            inner->cancel();
        }
    }

    bool cancelled = false;
    std::shared_ptr<HttpCall> inner;
};

}  // namespace

namespace {

struct Pending {
    QByteArray method;
    QUrl url;
    QByteArray body;
    bool hasBody = false;
    /// A refusal that carries a notice is an answer to `done`, not a failure.
    bool readsNotices = false;
    HttpCallback done;
    std::shared_ptr<ClientCall> call = std::make_shared<ClientCall>();
};

void attempt(const std::shared_ptr<detail::ClientShared>& shared,
             const std::shared_ptr<Pending>& pending, bool retried);

void finishWithStatus(const Pending& pending, const HttpResponse& response) {
    const QString text = QString::fromUtf8(response.body);
    const QString message =
        planRefusalText(response.body)
            .value_or(text.isEmpty()
                          ? QStringLiteral("Request failed: %1 %2")
                                .arg(QString::fromLatin1(pending.method), pending.url.path())
                          : text);
    pending.done(std::unexpected(Error{ErrorKind::ServerStatus, message, response.status}));
}

void onAnswer(const std::shared_ptr<detail::ClientShared>& shared,
              const std::shared_ptr<Pending>& pending, bool retried, Result<HttpResponse> answer) {
    if (!answer) {
        pending->done(std::unexpected(std::move(answer.error())));
        return;
    }
    if (answer->status == 401) {
        const Error unauthorized{ErrorKind::Unauthorized, u"Unauthorized"_s, 401};
        // The refresh succeeded, so the session is alive: the server can
        // briefly refuse a token the identity provider has just issued.
        // Fail this request and keep the session; the next one tries again.
        if (retried) {
            pending->done(std::unexpected(unauthorized));
            return;
        }
        if (shared->tokens == nullptr) {
            if (shared->onUnauthorized) {
                shared->onUnauthorized();
            }
            pending->done(std::unexpected(unauthorized));
            return;
        }
        shared->tokens->refresh(
            [shared, pending, unauthorized](Result<std::optional<QString>> fresh) {
                if (pending->call->cancelled) {
                    pending->done(std::unexpected(Error{ErrorKind::Cancelled, u"cancelled"_s}));
                    return;
                }
                if (!fresh) {
                    // The refresh could not be tried: not a verdict on the session.
                    pending->done(std::unexpected(std::move(fresh.error())));
                    return;
                }
                if (!fresh->has_value()) {
                    if (shared->onUnauthorized) {
                        shared->onUnauthorized();
                    }
                    pending->done(std::unexpected(unauthorized));
                    return;
                }
                attempt(shared, pending, true);
            });
        return;
    }
    const bool explained = pending->readsNotices && answer->status == kForbidden &&
                           carriesNotice(answer->body);
    if ((answer->status < 200 || answer->status >= 300) && !explained) {
        finishWithStatus(*pending, *answer);
        return;
    }
    pending->done(std::move(*answer));
}

void dispatch(const std::shared_ptr<detail::ClientShared>& shared,
              const std::shared_ptr<Pending>& pending, const std::optional<QString>& token,
              bool retried) {
    HttpRequest request;
    request.method = pending->method;
    request.url = pending->url;
    if (token.has_value() && !token->isEmpty()) {
        request.headers.append(
            {QByteArrayLiteral("Authorization"), "Bearer " + token->toUtf8()});
    }
    request.headers.append({QByteArrayLiteral("Accept"), QByteArrayLiteral("application/json")});
    if (pending->hasBody) {
        request.headers.append(
            {QByteArrayLiteral("Content-Type"), QByteArrayLiteral("application/json")});
        request.body = pending->body;
    }
    pending->call->inner = shared->transport->send(
        std::move(request), [shared, pending, retried](Result<HttpResponse> answer) {
            onAnswer(shared, pending, retried, std::move(answer));
        });
}

void attempt(const std::shared_ptr<detail::ClientShared>& shared,
             const std::shared_ptr<Pending>& pending, bool retried) {
    if (pending->call->cancelled) {
        pending->done(std::unexpected(Error{ErrorKind::Cancelled, u"cancelled"_s}));
        return;
    }
    if (shared->tokens == nullptr) {
        dispatch(shared, pending, std::nullopt, retried);
        return;
    }
    shared->tokens->accessToken([shared, pending, retried](Result<std::optional<QString>> token) {
        if (pending->call->cancelled) {
            pending->done(std::unexpected(Error{ErrorKind::Cancelled, u"cancelled"_s}));
            return;
        }
        if (!token) {
            pending->done(std::unexpected(std::move(token.error())));
            return;
        }
        dispatch(shared, pending, *token, retried);
    });
}

}  // namespace

namespace {

enum class Refusals { Fail, ReadNotice };

/// What the typed methods share: one request, its answer read by `parse`.
template <typename T, typename Parse>
Call fetch(const std::shared_ptr<detail::ClientShared>& shared, const QByteArray& method,
           const QString& path, const QByteArray& query, std::optional<QJsonValue> body,
           Parse parse, Reply<T> reply, Refusals refusals = Refusals::Fail) {
    auto pending = std::make_shared<Pending>();
    pending->readsNotices = refusals == Refusals::ReadNotice;
    pending->method = method;
    QByteArray target = shared->baseUrl.toUtf8() + path.toUtf8();
    if (!query.isEmpty()) {
        target += '?' + query;
    }
    pending->url = QUrl::fromEncoded(target);
    if (body.has_value()) {
        pending->hasBody = true;
        pending->body = body->isArray()
                            ? QJsonDocument(body->toArray()).toJson(QJsonDocument::Compact)
                            : QJsonDocument(body->toObject()).toJson(QJsonDocument::Compact);
    }
    pending->done = [parse = std::move(parse),
                     reply = std::move(reply)](Result<HttpResponse> answer) mutable {
        if (!answer) {
            reply(std::unexpected(std::move(answer.error())));
            return;
        }
        reply(parse(*answer));
    };
    attempt(shared, pending, false);
    return pending->call;
}

Result<QJsonObject> objectOf(const HttpResponse& response) {
    return json::parseObject(response.body);
}

}  // namespace

HaloClient::HaloClient(Options options)
    : shared_(std::make_shared<detail::ClientShared>(detail::ClientShared{
          options.baseUrl.endsWith(u'/') ? options.baseUrl.chopped(1) : options.baseUrl,
          std::move(options.transport), std::move(options.tokens),
          std::move(options.onUnauthorized)})) {}

const QString& HaloClient::baseUrl() const noexcept {
    return shared_->baseUrl;
}

Call HaloClient::getHealth(Reply<bool> reply) {
    return fetch<bool>(
        shared_, "GET", u"/health"_s, {}, std::nullopt,
        [](const HttpResponse& response) -> Result<bool> {
            auto object = objectOf(response);
            if (!object) {
                return std::unexpected(std::move(object.error()));
            }
            return object->value(u"ok"_s).toBool(false);
        },
        std::move(reply));
}

Call HaloClient::getAuthConfig(Reply<AuthConfig> reply) {
    return fetch<AuthConfig>(
        shared_, "GET", u"/auth/config"_s, {}, std::nullopt,
        [](const HttpResponse& response) -> Result<AuthConfig> {
            auto object = objectOf(response);
            return object ? readAuthConfig(*object) : std::unexpected(std::move(object.error()));
        },
        std::move(reply));
}

Call HaloClient::getMe(Reply<Me> reply) {
    return fetch<Me>(
        shared_, "GET", u"/auth/me"_s, {}, std::nullopt,
        [](const HttpResponse& response) -> Result<Me> {
            auto object = objectOf(response);
            return object ? readMe(*object) : std::unexpected(std::move(object.error()));
        },
        std::move(reply));
}

Call HaloClient::getAvatar(Reply<std::optional<QByteArray>> reply) {
    // A 404 is the answer "no picture", not a failure.
    return fetch<std::optional<QByteArray>>(
        shared_, "GET", u"/auth/avatar"_s, {}, std::nullopt,
        [](const HttpResponse& response) -> Result<std::optional<QByteArray>> {
            return std::optional<QByteArray>(response.body);
        },
        [reply = std::move(reply)](Result<std::optional<QByteArray>> result) {
            if (!result && result.error().kind == ErrorKind::ServerStatus &&
                result.error().status == 404) {
                reply(std::optional<QByteArray>());
                return;
            }
            reply(std::move(result));
        });
}

Call HaloClient::getAddons(Reply<AddonsResponse> reply) {
    return fetch<AddonsResponse>(
        shared_, "GET", u"/addons"_s, {}, std::nullopt,
        [](const HttpResponse& response) -> Result<AddonsResponse> {
            auto object = objectOf(response);
            return object ? readAddons(*object) : std::unexpected(std::move(object.error()));
        },
        std::move(reply));
}

namespace {

Result<QList<AddonEntry>> addonEntriesOf(const HttpResponse& response) {
    auto array = json::parseArray(response.body);
    return array ? readAddonEntries(*array) : std::unexpected(std::move(array.error()));
}

Result<std::monostate> nothingOf(const HttpResponse&) {
    return std::monostate{};
}

}  // namespace

Call HaloClient::putAddons(const QStringList& transportUrls, Reply<QList<AddonEntry>> reply) {
    return fetch<QList<AddonEntry>>(shared_, "PUT", u"/addons"_s, {}, stringArray(transportUrls),
                                    addonEntriesOf, std::move(reply));
}

Call HaloClient::patchAddon(const QString& addonId, bool hideCatalogs,
                            Reply<std::monostate> reply) {
    return fetch<std::monostate>(
        shared_, "PATCH", u"/addons/"_s + QString::fromLatin1(encode(addonId)), {},
        QJsonObject{{u"hideCatalogs"_s, hideCatalogs}}, nothingOf, std::move(reply));
}

Call HaloClient::getCatalog(const QString& addonId, const QString& type, const QString& id,
                            const QMap<QString, QString>& extra, Reply<QJsonObject> reply) {
    Query query;
    query.add(u"addon"_s, addonId).add(u"type"_s, type).add(u"id"_s, id);
    for (auto it = extra.cbegin(); it != extra.cend(); ++it) {
        query.add(it.key(), it.value());
    }
    return fetch<QJsonObject>(
        shared_, "GET", u"/catalog"_s, query.text(), std::nullopt,
        [](const HttpResponse& response) -> Result<QJsonObject> {
            auto object = objectOf(response);
            return object ? Result<QJsonObject>(withoutActionEntries(std::move(*object)))
                          : std::unexpected(std::move(object.error()));
        },
        std::move(reply));
}

namespace {

/// Asks the server to leave the account's own add-ons out.
void addServerAddons(Query& query, ServerAddons addons) {
    if (addons == ServerAddons::Global) {
        query.add(u"ownAddons"_s, u"device"_s);
    }
}

}  // namespace

Call HaloClient::getMeta(const QString& type, const QString& id, Reply<QJsonObject> reply) {
    return getMeta(ServerAddons::All, type, id, std::move(reply));
}

Call HaloClient::getMeta(ServerAddons addons, const QString& type, const QString& id,
                         Reply<QJsonObject> reply) {
    Query query;
    query.add(u"type"_s, type).add(u"id"_s, id);
    addServerAddons(query, addons);
    return fetch<QJsonObject>(shared_, "GET", u"/meta"_s, query.text(), std::nullopt, objectOf,
                              std::move(reply));
}

Call HaloClient::getStreams(const QString& type, const QString& videoId,
                            const StreamRankingInput& rankingInput, Reply<QJsonObject> reply) {
    return getStreams(ServerAddons::All, type, videoId, rankingInput, std::move(reply));
}

Call HaloClient::getStreams(ServerAddons addons, const QString& type, const QString& videoId,
                            const StreamRankingInput& rankingInput, Reply<QJsonObject> reply) {
    const StreamRankingInput ranking = normalizeRankingInput(rankingInput);
    Query query;
    query.add(u"type"_s, type).add(u"videoId"_s, videoId);
    if (ranking.lineMbps > 0.0) {
        query.add(u"lineMbps"_s, QString::number(ranking.lineMbps, 'g', 15));
    }
    if (ranking.runtimeSeconds > 0) {
        query.add(u"runtimeSeconds"_s, QString::number(ranking.runtimeSeconds));
    }
    addServerAddons(query, addons);
    return fetch<QJsonObject>(
        shared_, "GET", u"/streams"_s, query.text(), std::nullopt,
        [](const HttpResponse& response) -> Result<QJsonObject> {
            auto object = objectOf(response);
            if (!object) {
                return std::unexpected(std::move(object.error()));
            }
            if (response.status == kForbidden) {
                return noStreamsBecause(*object);
            }
            return withoutActionStreams(std::move(*object));
        },
        std::move(reply), Refusals::ReadNotice);
}

Call HaloClient::getNextEpisode(const NextEpisodeQuery& episode, Reply<QJsonObject> reply) {
    return getNextEpisode(ServerAddons::All, episode, std::move(reply));
}

Call HaloClient::getNextEpisode(ServerAddons addons, const NextEpisodeQuery& episode,
                                Reply<QJsonObject> reply) {
    Query query;
    query.add(u"type"_s, episode.type)
        .add(u"metaId"_s, episode.metaId)
        .add(u"videoId"_s, episode.videoId);
    if (!episode.addonId.isEmpty()) {
        query.add(u"addon"_s, episode.addonId);
    }
    if (!episode.bingeGroup.isEmpty()) {
        query.add(u"bingeGroup"_s, episode.bingeGroup);
    }
    addServerAddons(query, addons);
    return fetch<QJsonObject>(
        shared_, "GET", u"/next-episode"_s, query.text(), std::nullopt,
        [](const HttpResponse& response) -> Result<QJsonObject> {
            auto object = objectOf(response);
            return object ? Result<QJsonObject>(withoutActionNextStream(std::move(*object)))
                          : std::unexpected(std::move(object.error()));
        },
        std::move(reply));
}

Call HaloClient::getSubtitles(const QString& type, const QString& videoId,
                              const SubtitleQuery& subtitle, Reply<QJsonObject> reply) {
    return getSubtitles(ServerAddons::All, type, videoId, subtitle, std::move(reply));
}

Call HaloClient::getSubtitles(ServerAddons addons, const QString& type, const QString& videoId,
                              const SubtitleQuery& subtitle, Reply<QJsonObject> reply) {
    Query query;
    query.add(u"type"_s, type).add(u"videoId"_s, videoId);
    if (!subtitle.videoHash.isEmpty()) {
        query.add(u"videoHash"_s, subtitle.videoHash);
    }
    if (subtitle.videoSize.has_value()) {
        query.add(u"videoSize"_s, QString::number(*subtitle.videoSize));
    }
    if (!subtitle.filename.isEmpty()) {
        query.add(u"filename"_s, subtitle.filename);
    }
    addServerAddons(query, addons);
    return fetch<QJsonObject>(shared_, "GET", u"/subtitles"_s, query.text(), std::nullopt, objectOf,
                              std::move(reply));
}

namespace {

Result<QList<LibraryItem>> libraryOf(const HttpResponse& response) {
    auto array = json::parseArray(response.body);
    return array ? readLibrary(*array) : std::unexpected(std::move(array.error()));
}

Result<QList<WatchState>> watchStatesOf(const HttpResponse& response) {
    auto array = json::parseArray(response.body);
    return array ? readWatchStates(*array) : std::unexpected(std::move(array.error()));
}

Result<SettingsPayload> settingsOf(const HttpResponse& response) {
    auto object = json::parseObject(response.body);
    return object ? readSettings(*object) : std::unexpected(std::move(object.error()));
}

}  // namespace

Call HaloClient::getLibrary(Reply<QList<LibraryItem>> reply) {
    return fetch<QList<LibraryItem>>(shared_, "GET", u"/library"_s, {}, std::nullopt, libraryOf,
                                     std::move(reply));
}

Call HaloClient::putLibrary(const QList<LibraryItem>& items, Reply<QList<LibraryItem>> reply) {
    QJsonArray array;
    for (const LibraryItem& item : items) {
        array.append(writeLibraryItem(item));
    }
    return fetch<QList<LibraryItem>>(shared_, "PUT", u"/library"_s, {}, array, libraryOf,
                                     std::move(reply));
}

Call HaloClient::getWatchStates(Reply<QList<WatchState>> reply) {
    return fetch<QList<WatchState>>(shared_, "GET", u"/watch-state"_s, {}, std::nullopt,
                                    watchStatesOf, std::move(reply));
}

Call HaloClient::putWatchStates(const QList<WatchState>& states, Reply<QList<WatchState>> reply) {
    QJsonArray array;
    for (const WatchState& state : states) {
        array.append(writeWatchState(state));
    }
    return fetch<QList<WatchState>>(shared_, "PUT", u"/watch-state"_s, {}, array, watchStatesOf,
                                    std::move(reply));
}

Call HaloClient::getSettings(Reply<SettingsPayload> reply) {
    return fetch<SettingsPayload>(shared_, "GET", u"/settings"_s, {}, std::nullopt, settingsOf,
                                  std::move(reply));
}

Call HaloClient::putSettings(const QJsonObject& value, qint64 updatedAt,
                             Reply<SettingsPayload> reply) {
    return fetch<SettingsPayload>(
        shared_, "PUT", u"/settings"_s, {},
        QJsonObject{{u"value"_s, value}, {u"updatedAt"_s, static_cast<double>(updatedAt)}},
        settingsOf, std::move(reply));
}

Call HaloClient::getCapabilities(Reply<QJsonObject> reply) {
    return fetch<QJsonObject>(shared_, "GET", u"/capabilities"_s, {}, std::nullopt, objectOf,
                              [reply = std::move(reply)](Result<QJsonObject> result) {
                                  if (!result && result.error().kind == ErrorKind::ServerStatus &&
                                      result.error().status == 404) {
                                      reply(QJsonObject());
                                      return;
                                  }
                                  reply(std::move(result));
                              });
}

Call HaloClient::searchPeople(const QString& query, Reply<QJsonObject> reply) {
    const QString trimmed = query.trimmed();
    if (trimmed.size() < 2 || trimmed.size() > 120) {
        return failLater<QJsonObject>(refusal(u"q must be 2 to 120 characters"_s),
                                      std::move(reply));
    }
    Query parameters;
    parameters.add(u"q"_s, trimmed);
    return fetch<QJsonObject>(shared_, "GET", u"/people/search"_s, parameters.text(), std::nullopt,
                              objectOf, std::move(reply));
}

Call HaloClient::getPerson(qint64 tmdbId, Reply<QJsonObject> reply) {
    if (tmdbId <= 0 || tmdbId > kMaxSafeInteger) {
        return failLater<QJsonObject>(refusal(u"tmdbId must be a positive whole number"_s),
                                      std::move(reply));
    }
    return fetch<QJsonObject>(shared_, "GET", u"/people/%1"_s.arg(tmdbId), {}, std::nullopt,
                              objectOf, std::move(reply));
}

Call HaloClient::lookup(const QString& source, const QString& id, Reply<QJsonObject> reply) {
    static const QRegularExpression tvdb(u"^\\d{1,10}\\z"_s);
    static const QRegularExpression imdb(u"^(?:tt|nm)\\d{1,10}\\z"_s);
    const bool tvdbSource = source == u"tvdb"_s;
    if (!(tvdbSource ? tvdb : imdb).match(id).hasMatch()) {
        return failLater<QJsonObject>(refusal(u"not a %1 id"_s.arg(source)), std::move(reply));
    }
    Query query;
    query.add(u"source"_s, source).add(u"id"_s, id);
    return fetch<QJsonObject>(shared_, "GET", u"/lookup"_s, query.text(), std::nullopt, objectOf,
                              std::move(reply));
}

Call HaloClient::addMagnet(const QString& infoHash, const QString& name, Reply<QJsonObject> reply) {
    static const QRegularExpression hash(u"^[0-9a-f]{40}\\z"_s);
    if (!hash.match(infoHash).hasMatch()) {
        return failLater<QJsonObject>(refusal(u"infoHash must be 40 lower-case hex characters"_s),
                                      std::move(reply));
    }
    QJsonObject body{{u"infoHash"_s, infoHash}};
    if (!name.isEmpty()) {
        body.insert(u"name"_s, name);
    }
    return fetch<QJsonObject>(shared_, "POST", u"/magnets"_s, {}, body, objectOf, std::move(reply));
}

Call HaloClient::getMagnet(const QString& id, Reply<QJsonObject> reply) {
    if (!isMagnetId(id)) {
        return failLater<QJsonObject>(refusal(u"not a magnet request id"_s), std::move(reply));
    }
    return fetch<QJsonObject>(shared_, "GET", u"/magnets/"_s + id, {}, std::nullopt, objectOf,
                              std::move(reply));
}

Call HaloClient::forgetMagnet(const QString& id, Reply<std::monostate> reply) {
    if (!isMagnetId(id)) {
        return failLater<std::monostate>(refusal(u"not a magnet request id"_s), std::move(reply));
    }
    return fetch<std::monostate>(shared_, "DELETE", u"/magnets/"_s + id, {}, std::nullopt,
                                 nothingOf, std::move(reply));
}

Call HaloClient::getAllowance(const QString& videoId, Reply<Allowance> reply) {
    Query query;
    addTimeZone(query);
    if (!videoId.isEmpty()) {
        query.add(u"videoId"_s, videoId);
    }
    return fetch<Allowance>(
        shared_, "GET", u"/allowance"_s, query.text(), std::nullopt,
        [](const HttpResponse& response) -> Result<Allowance> {
            auto object = objectOf(response);
            return object ? Result<Allowance>(readAllowance(*object))
                          : std::unexpected(std::move(object.error()));
        },
        std::move(reply));
}

Call HaloClient::reportPlayback(const PlaybackReport& report, Reply<PlaybackVerdict> reply) {
    Query query;
    addTimeZone(query);
    return fetch<PlaybackVerdict>(
        shared_, "POST", u"/playback"_s, query.text(), playbackReportBody(report),
        [](const HttpResponse& response) -> Result<PlaybackVerdict> {
            auto object = objectOf(response);
            return object ? Result<PlaybackVerdict>(readPlaybackVerdict(*object))
                          : std::unexpected(std::move(object.error()));
        },
        std::move(reply));
}

QString HaloClient::proxyUrl(const QString& target) const {
    return shared_->baseUrl + u"/addon-proxy?url="_s + QString::fromLatin1(encode(target));
}

}  // namespace halo::core
