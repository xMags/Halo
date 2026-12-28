#include "addons/AddonResolver.h"

#include "addons/AddonProtocol.h"
#include "async/CallGroup.h"
#include "net/CrossHostRequest.h"
#include "rules/ActionEntries.h"
#include "rules/Descriptions.h"
#include "rules/NextVideo.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QTimer>

#include <utility>
#include <vector>

namespace halo::core::addons {

using Qt::Literals::StringLiterals::operator""_s;

struct detail::ResolverShared {
    std::shared_ptr<HttpTransport> transport;
    int timeoutMilliseconds = AddonResolver::kDefaultTimeoutMilliseconds;
    std::function<qint64()> now;
};

namespace {

using SharedPtr = std::shared_ptr<const detail::ResolverShared>;
using JsonAnswer = std::expected<QJsonValue, AddonFetchError>;
using JsonReply = std::function<void(JsonAnswer)>;

/// The most an add-on answer may weigh; a larger one is no protocol answer.
constexpr qint64 kMaxAnswerBytes = 16LL * 1024 * 1024;
/// The transport's own limit sits past the request's budget, so the
/// budget's timer is what ends a slow add-on and the failure reads as a
/// timeout.
constexpr int kTransportGraceMilliseconds = 2'000;

constexpr int kMaxCatalogExtras = 8;
constexpr qsizetype kMaxCatalogExtraKeyLength = 64;
constexpr qsizetype kMaxCatalogExtraValueLength = 256;
constexpr qsizetype kMaxSubtitleFilenameLength = 1'024;

/// Add-ons that answer an IMDb id with a pictured cast (`app_extras.cast`),
/// by manifest id. The TMDB add-on does, though its manifest claims only its
/// own `tmdb:` ids, so resolution would never otherwise ask it.
const QStringList& picturedCastAddons() {
    static const QStringList ids{u"tmdb-addon"_s};
    return ids;
}

Error cancelledError() {
    return Error{ErrorKind::Cancelled, u"cancelled"_s};
}

/// One add-on request with its own time budget.
class AddonRequest final : public HttpCall {
public:
    void cancel() override {
        if (inner != nullptr) {
            inner->cancel();
        }
    }

    std::shared_ptr<HttpCall> inner;
    bool answered = false;
    bool timedOut = false;
};

QJsonValue parseBody(QByteArray body, bool& valid) {
    // A leading byte-order mark is not JSON, though `Response.json()` skips it.
    if (body.startsWith("\xEF\xBB\xBF")) {
        body.remove(0, 3);
    }
    QJsonParseError error{};
    const QJsonDocument document = QJsonDocument::fromJson(body, &error);
    valid = error.error == QJsonParseError::NoError;
    if (!valid) {
        return {};
    }
    return document.isArray() ? QJsonValue(document.array()) : QJsonValue(document.object());
}

/// GETs `url` and reads its JSON. Its handle cancels the request.
std::shared_ptr<HttpCall> getJson(const SharedPtr& shared, const QUrl& url, JsonReply reply) {
    auto request = std::make_shared<AddonRequest>();
    HttpRequest http;
    http.method = QByteArrayLiteral("GET");
    http.url = url;
    http.headers.append({QByteArrayLiteral("Accept"), QByteArrayLiteral("application/json")});
    http.maxBodyBytes = kMaxAnswerBytes;
    http.timeoutMilliseconds = shared->timeoutMilliseconds + kTransportGraceMilliseconds;
    request->inner = sendAcrossHosts(
        shared->transport, std::move(http),
        [request, reply = std::move(reply)](Result<HttpResponse> answer) {
            request->answered = true;
            if (!answer) {
                reply(std::unexpected(AddonFetchError{request->timedOut ? AddonFailure::Timeout
                                                                        : AddonFailure::Unavailable}));
                return;
            }
            if (answer->status < 200 || answer->status >= 300) {
                reply(std::unexpected(AddonFetchError{AddonFailure::UpstreamHttp, answer->status}));
                return;
            }
            bool valid = false;
            QJsonValue value = parseBody(std::move(answer->body), valid);
            if (!valid) {
                reply(std::unexpected(AddonFetchError{AddonFailure::InvalidResponse}));
                return;
            }
            reply(std::move(value));
        });
    QTimer::singleShot(shared->timeoutMilliseconds, [request] {
        if (request->answered) {
            return;
        }
        request->timedOut = true;
        request->cancel();
    });
    return request;
}

/// Whether an add-on's answer names a title. Add-ons answer 200 for ids they
/// do not know, with `{meta: null}`, `{meta: {}}` or `{}`: that is a miss.
bool describesTitle(const QJsonValue& answer) {
    if (!answer.isObject()) {
        return false;
    }
    const QJsonValue meta = answer.toObject().value(u"meta"_s);
    if (!meta.isObject()) {
        return false;
    }
    const QJsonValue id = meta.toObject().value(u"id"_s);
    return id.isString() && !id.toString().isEmpty();
}

bool hasPicturedCast(const QJsonObject& meta) {
    const QJsonArray cast =
        meta.value(u"app_extras"_s).toObject().value(u"cast"_s).toArray();
    for (const QJsonValue& person : cast) {
        const QJsonValue photo = person.toObject().value(u"photo"_s);
        if (photo.isString() && !photo.toString().isEmpty()) {
            return true;
        }
    }
    return false;
}

QJsonObject addonLabel(const ResolvableAddon& addon) {
    return QJsonObject{{u"id"_s, addon.id},
                       {u"name"_s, safeAddonName(addon.manifest.value(u"name"_s))}};
}

/// The first add-on, from `index` on, that describes the title; one at a
/// time, in priority order.
void resolveMetaFrom(const SharedPtr& shared, const std::shared_ptr<CallGroup>& group,
                     std::shared_ptr<const QList<ResolvableAddon>> addons, qsizetype index,
                     QString type, QString id,
                     std::function<void(std::optional<QJsonObject>)> done) {
    while (index < addons->size() &&
           !supportsResource(addons->at(index).manifest, u"meta"_s, type, id)) {
        ++index;
    }
    if (group->cancelled() || index >= addons->size()) {
        // Answered from the event loop, as every answer is.
        QTimer::singleShot(0, [done = std::move(done)] { done(std::nullopt); });
        return;
    }
    const ResolvableAddon& addon = addons->at(index);
    group->add(getJson(
        shared, resourceUrl(addon.transportUrl, u"meta"_s, type, id),
        [shared, group, addons, index, type, id, done](JsonAnswer answer) mutable {
            if (answer && describesTitle(*answer)) {
                QJsonObject response = answer->toObject();
                response.insert(u"meta"_s,
                                withWholeWords(response.value(u"meta"_s).toObject()));
                done(std::move(response));
                return;
            }
            // Try the next add-on that can describe this id.
            resolveMetaFrom(shared, group, std::move(addons), index + 1, std::move(type),
                            std::move(id), std::move(done));
        }));
}

/// The settled answers of several add-on requests, in the add-ons' order.
struct FanOut {
    std::vector<std::optional<JsonAnswer>> answers;
    qsizetype remaining = 0;
};

/// Asks each add-on with `url`, all at once, and calls `done` with every
/// answer once all have settled.
void askAll(const SharedPtr& shared, const std::shared_ptr<CallGroup>& group,
            const QList<ResolvableAddon>& addons,
            const std::function<QUrl(const ResolvableAddon&)>& url,
            std::function<void(std::vector<JsonAnswer>)> done) {
    if (addons.isEmpty()) {
        QTimer::singleShot(0, [done = std::move(done)] { done({}); });
        return;
    }
    auto state = std::make_shared<FanOut>();
    state->answers.resize(static_cast<std::size_t>(addons.size()));
    state->remaining = addons.size();
    auto finish = std::make_shared<std::function<void(std::vector<JsonAnswer>)>>(std::move(done));
    for (qsizetype i = 0; i < addons.size(); ++i) {
        group->add(getJson(shared, url(addons.at(i)), [state, finish, i](JsonAnswer answer) {
            state->answers[static_cast<std::size_t>(i)] = std::move(answer);
            if (--state->remaining > 0) {
                return;
            }
            std::vector<JsonAnswer> settled;
            settled.reserve(state->answers.size());
            for (std::optional<JsonAnswer>& entry : state->answers) {
                settled.push_back(std::move(*entry));
            }
            (*finish)(std::move(settled));
        }));
    }
}

QList<ResolvableAddon> capableOf(const QList<ResolvableAddon>& addons, const QString& resource,
                                 const QString& type, const QString& id) {
    QList<ResolvableAddon> capable;
    for (const ResolvableAddon& addon : addons) {
        if (supportsResource(addon.manifest, resource, type, id)) {
            capable.append(addon);
        }
    }
    return capable;
}

Error catalogError(const AddonFetchError& error) {
    switch (error.failure) {
    case AddonFailure::UpstreamHttp:
        return Error{ErrorKind::ServerStatus, u"the add-on answered %1"_s.arg(error.status),
                     error.status};
    case AddonFailure::InvalidResponse:
        return Error{ErrorKind::InvalidResponse, u"the add-on's answer is not a catalog"_s};
    case AddonFailure::Timeout:
        return Error{ErrorKind::Network, u"the add-on did not answer in time"_s};
    case AddonFailure::Unavailable:
        break;
    }
    return Error{ErrorKind::Network, u"the add-on could not be reached"_s};
}

}  // namespace

AddonResolver::AddonResolver(Options options)
    : shared_(std::make_shared<const detail::ResolverShared>(detail::ResolverShared{
          std::move(options.transport), options.timeoutMilliseconds,
          options.now ? std::move(options.now)
                      : std::function<qint64()>([] { return QDateTime::currentMSecsSinceEpoch(); })})) {}

QString AddonResolver::catalogExtraProblem(const QMap<QString, QString>& extra) {
    if (extra.size() > kMaxCatalogExtras) {
        return u"too many extra params"_s;
    }
    for (auto it = extra.cbegin(); it != extra.cend(); ++it) {
        if (it.key().size() > kMaxCatalogExtraKeyLength ||
            it.value().size() > kMaxCatalogExtraValueLength) {
            return u"extra param too long"_s;
        }
    }
    return {};
}

QString AddonResolver::subtitleQueryProblem(const SubtitleQuery& query) {
    static const QRegularExpression hash(u"^[0-9a-fA-F]{16}\\z"_s);
    if (!query.videoHash.isEmpty() && !hash.match(query.videoHash).hasMatch()) {
        return u"videoHash must be 16 hex chars"_s;
    }
    if (query.videoSize.has_value() && *query.videoSize <= 0) {
        return u"videoSize must be a positive integer"_s;
    }
    if (query.filename.size() > kMaxSubtitleFilenameLength) {
        return u"filename too long"_s;
    }
    return {};
}

Call AddonResolver::fetchCatalog(const ResolvableAddon& addon, const QString& type,
                                 const QString& id, const QMap<QString, QString>& extra,
                                 Reply<QJsonObject> reply) const {
    QList<QPair<QString, QString>> pairs;
    for (auto it = extra.cbegin(); it != extra.cend(); ++it) {
        pairs.append({it.key(), it.value()});
    }
    auto group = std::make_shared<CallGroup>();
    group->add(getJson(
        shared_, resourceUrl(addon.transportUrl, u"catalog"_s, type, id, pairs),
        [group, reply = std::move(reply)](JsonAnswer answer) {
            if (group->cancelled()) {
                reply(std::unexpected(cancelledError()));
                return;
            }
            if (!answer) {
                reply(std::unexpected(catalogError(answer.error())));
                return;
            }
            if (!answer->isObject() || !answer->toObject().value(u"metas"_s).isArray()) {
                reply(std::unexpected(catalogError({AddonFailure::InvalidResponse})));
                return;
            }
            QJsonObject catalog = answer->toObject();
            QJsonArray kept;
            for (const QJsonValue& value : catalog.value(u"metas"_s).toArray()) {
                const QJsonObject meta = value.toObject();
                const QJsonValue metaId = meta.value(u"id"_s);
                const QJsonValue name = meta.value(u"name"_s);
                if (metaId.isString() &&
                    isActionEntry(metaId.toString(), name.isString()
                                                         ? std::optional<QString>(name.toString())
                                                         : std::nullopt)) {
                    continue;
                }
                kept.append(value.isObject() ? QJsonValue(withWholeWords(meta)) : value);
            }
            catalog.insert(u"metas"_s, kept);
            reply(std::move(catalog));
        }));
    return group;
}

Call AddonResolver::resolveMetaWithCast(const QList<ResolvableAddon>& addons, const QString& type,
                                        const QString& id,
                                        Reply<std::optional<QJsonObject>> reply) const {
    static const QRegularExpression imdbId(u"^tt\\d{1,10}\\z"_s);
    auto group = std::make_shared<CallGroup>();
    std::optional<ResolvableAddon> castSource;
    if (imdbId.match(id).hasMatch()) {
        for (const ResolvableAddon& addon : addons) {
            if (picturedCastAddons().contains(addon.manifest.value(u"id"_s).toString()) &&
                supportsResource(addon.manifest, u"meta"_s, type)) {
                castSource = addon;
                break;
            }
        }
    }

    struct Joined {
        std::optional<std::optional<QJsonObject>> meta;
        std::optional<std::optional<QJsonArray>> cast;
    };
    auto joined = std::make_shared<Joined>();
    auto finish = [group, joined, reply = std::move(reply)] {
        if (!joined->meta.has_value() || !joined->cast.has_value()) {
            return;
        }
        if (group->cancelled()) {
            reply(std::unexpected(cancelledError()));
            return;
        }
        std::optional<QJsonObject> answer = std::move(*joined->meta);
        const std::optional<QJsonArray>& cast = *joined->cast;
        if (!answer.has_value() || !cast.has_value()) {
            reply(std::move(answer));
            return;
        }
        QJsonObject meta = answer->value(u"meta"_s).toObject();
        if (hasPicturedCast(meta)) {
            reply(std::move(answer));
            return;
        }
        QJsonObject extras = meta.value(u"app_extras"_s).toObject();
        extras.insert(u"cast"_s, *cast);
        meta.insert(u"app_extras"_s, extras);
        answer->insert(u"meta"_s, meta);
        reply(std::move(answer));
    };
    auto finishShared = std::make_shared<decltype(finish)>(std::move(finish));

    resolveMetaFrom(shared_, group, std::make_shared<const QList<ResolvableAddon>>(addons), 0,
                    type, id, [joined, finishShared](std::optional<QJsonObject> meta) {
                        joined->meta.emplace(std::move(meta));
                        (*finishShared)();
                    });
    if (castSource.has_value()) {
        group->add(getJson(shared_, resourceUrl(castSource->transportUrl, u"meta"_s, type, id),
                           [joined, finishShared](JsonAnswer answer) {
                               joined->cast.emplace(answer ? sanitizeCast(answer->toObject()
                                                                        .value(u"meta"_s)
                                                                        .toObject()
                                                                        .value(u"app_extras"_s)
                                                                        .toObject()
                                                                        .value(u"cast"_s))
                                                     : std::nullopt);
                               (*finishShared)();
                           }));
    } else {
        joined->cast.emplace(std::nullopt);
    }
    return group;
}

Call AddonResolver::resolveStreams(const QList<ResolvableAddon>& addons, const QString& type,
                                   const QString& videoId, Reply<QJsonObject> reply) const {
    auto group = std::make_shared<CallGroup>();
    const QList<ResolvableAddon> capable = capableOf(addons, u"stream"_s, type, videoId);
    askAll(shared_, group, capable,
           [type, videoId](const ResolvableAddon& addon) {
               return resourceUrl(addon.transportUrl, u"stream"_s, type, videoId);
           },
           [group, capable, reply = std::move(reply)](std::vector<JsonAnswer> answers) {
               if (group->cancelled()) {
                   reply(std::unexpected(cancelledError()));
                   return;
               }
               QJsonArray results;
               QJsonArray errors;
               for (qsizetype i = 0; i < capable.size(); ++i) {
                   const ResolvableAddon& addon = capable.at(i);
                   const JsonAnswer& answer = answers[static_cast<std::size_t>(i)];
                   const QJsonValue name = addon.manifest.value(u"name"_s);
                   if (!answer) {
                       errors.append(addonError(addon.id, name, answer.error().failure,
                                                answer.error().status));
                       continue;
                   }
                   const std::optional<QJsonArray> streams = normalizeStreams(*answer);
                   if (!streams.has_value()) {
                       errors.append(addonError(addon.id, name, AddonFailure::InvalidResponse));
                       continue;
                   }
                   if (!streams->isEmpty()) {
                       results.append(QJsonObject{{u"addon"_s, addonLabel(addon)},
                                                  {u"streams"_s, *streams}});
                   }
               }
               reply(QJsonObject{{u"results"_s, results}, {u"errors"_s, errors}});
           });
    return group;
}

Call AddonResolver::resolveSubtitles(const QList<ResolvableAddon>& addons, const QString& type,
                                     const QString& videoId, const SubtitleQuery& query,
                                     Reply<QJsonObject> reply) const {
    QList<QPair<QString, QString>> extra;
    if (!query.videoHash.isEmpty()) {
        extra.append({u"videoHash"_s, query.videoHash});
    }
    if (query.videoSize.has_value() && *query.videoSize != 0) {
        extra.append({u"videoSize"_s, QString::number(*query.videoSize)});
    }
    if (!query.filename.isEmpty()) {
        extra.append({u"filename"_s, query.filename});
    }
    const bool hashMatched = !query.videoHash.isEmpty();
    auto group = std::make_shared<CallGroup>();
    const QList<ResolvableAddon> capable = capableOf(addons, u"subtitles"_s, type, videoId);
    askAll(shared_, group, capable,
           [type, videoId, extra](const ResolvableAddon& addon) {
               return resourceUrl(addon.transportUrl, u"subtitles"_s, type, videoId, extra);
           },
           [group, capable, hashMatched, reply = std::move(reply)](std::vector<JsonAnswer> answers) {
               if (group->cancelled()) {
                   reply(std::unexpected(cancelledError()));
                   return;
               }
               QJsonArray results;
               QJsonArray errors;
               for (qsizetype i = 0; i < capable.size(); ++i) {
                   const ResolvableAddon& addon = capable.at(i);
                   const JsonAnswer& answer = answers[static_cast<std::size_t>(i)];
                   const QJsonValue name = addon.manifest.value(u"name"_s);
                   if (!answer) {
                       errors.append(addonError(addon.id, name, answer.error().failure,
                                                answer.error().status));
                       continue;
                   }
                   const std::optional<QJsonArray> subtitles = normalizeSubtitles(*answer);
                   if (!subtitles.has_value()) {
                       errors.append(addonError(addon.id, name, AddonFailure::InvalidResponse));
                       continue;
                   }
                   results.append(QJsonObject{{u"addon"_s, addonLabel(addon)},
                                              {u"subtitles"_s, *subtitles}});
               }
               reply(QJsonObject{{u"results"_s, results},
                                 {u"errors"_s, errors},
                                 {u"hashMatched"_s, hashMatched}});
           });
    return group;
}

Call AddonResolver::resolveNextEpisode(const QList<ResolvableAddon>& addons,
                                       const NextEpisodeQuery& query,
                                       Reply<std::optional<QJsonObject>> reply) const {
    auto group = std::make_shared<CallGroup>();
    const SharedPtr shared = shared_;
    resolveMetaFrom(
        shared, group, std::make_shared<const QList<ResolvableAddon>>(addons), 0, query.type,
        query.metaId,
        [shared, group, addons, query, reply = std::move(reply)](std::optional<QJsonObject> meta) {
            if (group->cancelled()) {
                reply(std::unexpected(cancelledError()));
                return;
            }
            if (!meta.has_value()) {
                reply(std::optional<QJsonObject>());
                return;
            }
            const QJsonArray videos =
                meta->value(u"meta"_s).toObject().value(u"videos"_s).toArray();
            const std::optional<QJsonObject> next = nextVideo(videos, query.videoId, shared->now());
            if (!next.has_value()) {
                reply(std::optional<QJsonObject>(
                    QJsonObject{{u"video"_s, QJsonValue::Null}, {u"stream"_s, QJsonValue::Null}}));
                return;
            }
            // A missing add-on is benign: it was removed mid-playback. The
            // next episode is still reported, just without a stream.
            const ResolvableAddon* entry = nullptr;
            if (!query.addonId.isEmpty()) {
                for (const ResolvableAddon& addon : addons) {
                    if (addon.id == query.addonId) {
                        entry = &addon;
                        break;
                    }
                }
            }
            const QString nextId = next->value(u"id"_s).toString();
            if (entry == nullptr || query.bingeGroup.isEmpty() ||
                !supportsResource(entry->manifest, u"stream"_s, query.type, nextId)) {
                reply(std::optional<QJsonObject>(
                    QJsonObject{{u"video"_s, *next}, {u"stream"_s, QJsonValue::Null}}));
                return;
            }
            group->add(getJson(
                shared, resourceUrl(entry->transportUrl, u"stream"_s, query.type, nextId),
                [group, next = *next, bingeGroup = query.bingeGroup,
                 reply](JsonAnswer answer) {
                    if (group->cancelled()) {
                        reply(std::unexpected(cancelledError()));
                        return;
                    }
                    QJsonValue stream = QJsonValue::Null;
                    // Best effort: an add-on that fails falls back to the picker.
                    const std::optional<QJsonArray> streams =
                        answer ? normalizeStreams(*answer) : std::nullopt;
                    for (const QJsonValue& candidate : streams.value_or(QJsonArray())) {
                        const QJsonValue hint = candidate.toObject()
                                                    .value(u"behaviorHints"_s)
                                                    .toObject()
                                                    .value(u"bingeGroup"_s);
                        if (hint.isString() && hint.toString() == bingeGroup) {
                            stream = candidate;
                            break;
                        }
                    }
                    reply(std::optional<QJsonObject>(
                        QJsonObject{{u"video"_s, next}, {u"stream"_s, stream}}));
                }));
        });
    return group;
}

Call AddonResolver::fetchManifests(const QStringList& transportUrls,
                                   Reply<QList<ResolvedManifest>> reply) const {
    auto group = std::make_shared<CallGroup>();
    QList<ResolvableAddon> targets;
    for (const QString& url : transportUrls) {
        targets.append(ResolvableAddon{QString(), url, QJsonObject()});
    }
    askAll(shared_, group, targets,
           [](const ResolvableAddon& addon) { return manifestUrl(addon.transportUrl); },
           [group, transportUrls, reply = std::move(reply)](std::vector<JsonAnswer> answers) {
               if (group->cancelled()) {
                   reply(std::unexpected(cancelledError()));
                   return;
               }
               QList<ResolvedManifest> entries;
               for (qsizetype i = 0; i < transportUrls.size(); ++i) {
                   const JsonAnswer& answer = answers[static_cast<std::size_t>(i)];
                   if (!answer || !answer->isObject() || !isValidManifest(answer->toObject())) {
                       reply(std::unexpected(Error{
                           ErrorKind::InvalidResponse,
                           u"could not fetch a valid manifest for %1"_s.arg(transportUrls.at(i))}));
                       return;
                   }
                   entries.append(ResolvedManifest{transportUrls.at(i), answer->toObject()});
               }
               reply(std::move(entries));
           });
    return group;
}

}  // namespace halo::core::addons
