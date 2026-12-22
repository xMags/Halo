#include "api/AccountBackend.h"

#include "addons/AddonProtocol.h"
#include "addons/TurnedOffAddons.h"
#include "async/CallGroup.h"
#include "rules/Ranking.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonValue>

#include <utility>

namespace halo::core {

using Qt::Literals::StringLiterals::operator""_s;

namespace {

Error cancelled() {
    return Error{ErrorKind::Cancelled, u"cancelled"_s};
}

bool notFound(const Error& error) {
    return error.kind == ErrorKind::ServerStatus && error.status == 404;
}

/// The own add-ons that serve `resource` for this type and id.
QList<addons::ResolvableAddon> capable(const QList<addons::ResolvableAddon>& own,
                                       const QString& resource, const QString& type,
                                       const QString& id) {
    QList<addons::ResolvableAddon> list;
    for (const addons::ResolvableAddon& addon : own) {
        if (addons::supportsResource(addon.manifest, resource, type, id)) {
            list.append(addon);
        }
    }
    return list;
}

/// `first`'s list field followed by `second`'s.
QJsonArray joined(const QJsonObject& first, const QJsonObject& second, const QString& field) {
    QJsonArray list = first.value(field).toArray();
    for (const QJsonValue& value : second.value(field).toArray()) {
        list.append(value);
    }
    return list;
}

/// The first stream in a streams answer whose binge group is `bingeGroup`.
QJsonValue streamInGroup(const QJsonObject& answer, const QString& bingeGroup) {
    for (const QJsonValue& group : answer.value(u"results"_s).toArray()) {
        for (const QJsonValue& stream : group.toObject().value(u"streams"_s).toArray()) {
            const QJsonValue hint =
                stream.toObject().value(u"behaviorHints"_s).toObject().value(u"bingeGroup"_s);
            if (hint.isString() && hint.toString() == bingeGroup) {
                return stream;
            }
        }
    }
    return QJsonValue::Null;
}

/// Two answers asked at once, joined when both are in.
template <typename A, typename B>
struct Pair {
    std::optional<Result<A>> first;
    std::optional<Result<B>> second;
    [[nodiscard]] bool complete() const { return first.has_value() && second.has_value(); }
};

}  // namespace

AccountBackend::AccountBackend(Options options)
    : client_(options.client),
      resolver_(addons::AddonResolver::Options{
          options.transport, options.timeoutMilliseconds,
          options.now ? std::move(options.now)
                      : std::function<qint64()>([] { return QDateTime::currentMSecsSinceEpoch(); })}),
      alive_(std::make_shared<bool>(true)) {}

AccountBackend::~AccountBackend() {
    *alive_ = false;
    // Every waiting request still answers once, as cancelled.
    std::vector<PlanReady> waiting = std::move(waiting_);
    for (PlanReady& ready : waiting) {
        static_cast<void>(settleLater([ready = std::move(ready)] { ready(std::nullopt); }));
    }
}

QList<addons::ResolvableAddon> AccountBackend::askedHere(const AddonsResponse& addons) {
    QList<addons::ResolvableAddon> list;
    for (const AddonEntry& entry : addons.user) {
        if (entry.providedGlobally || !entry.transportUrl.has_value()) {
            continue;
        }
        list.append({entry.id, *entry.transportUrl, entry.manifest});
    }
    return list;
}

void AccountBackend::setTurnedOffAddons(QSet<QString> ids) {
    turnedOff_ = std::move(ids);
}

AccountBackend::Plan AccountBackend::currentPlan() const {
    if (serverSplits_ != true || !own_.has_value()) {
        return {};
    }
    QList<addons::ResolvableAddon> own;
    own.reserve(own_->size());
    for (const addons::ResolvableAddon& addon : *own_) {
        if (!addons::isTurnedOff(addon.id, addon.manifest, turnedOff_)) {
            own.append(addon);
        }
    }
    return {true, std::move(own)};
}

void AccountBackend::withPlan(PlanReady ready) {
    const bool known = serverSplits_ == false || (serverSplits_ == true && own_.has_value());
    if (known) {
        ready(currentPlan());
        return;
    }
    waiting_.push_back(std::move(ready));
    if (!learning_) {
        startLearning();
    }
}

void AccountBackend::startLearning() {
    learning_ = true;
    // The two facts are asked at once; each answer is kept as it arrives.
    auto pending = std::make_shared<int>(0);
    const auto settle = [this, alive = alive_, pending] {
        if (!*alive || --*pending > 0) {
            return;
        }
        finishLearning();
    };
    if (!serverSplits_.has_value()) {
        ++*pending;
    }
    if (!own_.has_value()) {
        ++*pending;
    }
    if (!serverSplits_.has_value()) {
        static_cast<void>(client_->getCapabilities(
            [this, alive = alive_, settle](Result<QJsonObject> answer) {
                if (*alive && answer) {
                    learnCapabilities(*answer);
                }
                settle();
            }));
    }
    if (!own_.has_value()) {
        static_cast<void>(client_->getAddons(
            [this, alive = alive_, settle, generation = listGeneration_](
                Result<AddonsResponse> answer) {
                if (*alive && answer) {
                    learnAddons(*answer, generation);
                }
                settle();
            }));
    }
}

void AccountBackend::finishLearning() {
    learning_ = false;
    // A fact that could not be learnt leaves this round asking the server
    // for everything; the next request asks again.
    std::vector<PlanReady> waiting = std::move(waiting_);
    waiting_.clear();
    const Plan plan = currentPlan();
    for (PlanReady& ready : waiting) {
        ready(plan);
    }
}

void AccountBackend::learnCapabilities(const QJsonObject& capabilities) {
    serverSplits_ = capabilities.value(u"ownAddonsOnDevice"_s).toBool(false);
}

void AccountBackend::learnAddons(const AddonsResponse& addons, quint64 generation) {
    if (generation != listGeneration_) {
        return;
    }
    own_ = askedHere(addons);
}

// Add-ons.

Call AccountBackend::getAddons(Reply<AddonsResponse> reply) {
    return client_->getAddons([this, alive = alive_, generation = listGeneration_,
                               reply = std::move(reply)](Result<AddonsResponse> answer) {
        if (*alive && answer) {
            learnAddons(*answer, generation);
        }
        reply(std::move(answer));
    });
}

Call AccountBackend::putAddons(const QStringList& transportUrls, Reply<QList<AddonEntry>> reply) {
    // Whatever was known is stale from now on, whichever way the save ends.
    ++listGeneration_;
    own_.reset();
    return client_->putAddons(transportUrls, [this, alive = alive_, reply = std::move(reply)](
                                                 Result<QList<AddonEntry>> answer) {
        if (*alive) {
            // An answer to a request started before the save is stale too.
            ++listGeneration_;
            own_.reset();
        }
        reply(std::move(answer));
    });
}

Call AccountBackend::patchAddon(const QString& addonId, bool hideCatalogs,
                                Reply<std::monostate> reply) {
    return client_->patchAddon(addonId, hideCatalogs, std::move(reply));
}

// Resolution.

Call AccountBackend::getCatalog(const QString& addonId, const QString& type, const QString& id,
                                const QMap<QString, QString>& extra, Reply<QJsonObject> reply) {
    auto group = std::make_shared<CallGroup>();
    withPlan([this, alive = alive_, group, resolver = resolver_, addonId, type, id, extra,
              reply = std::move(reply)](std::optional<Plan> plan) mutable {
        if (!plan.has_value() || !*alive || group->cancelled()) {
            reply(std::unexpected(cancelled()));
            return;
        }
        for (const addons::ResolvableAddon& addon : plan->own) {
            if (addon.id == addonId) {
                group->add(resolver.fetchCatalog(addon, type, id, extra, std::move(reply)));
                return;
            }
        }
        group->add(client_->getCatalog(addonId, type, id, extra, std::move(reply)));
    });
    return group;
}

Call AccountBackend::getMeta(const QString& type, const QString& id, Reply<QJsonObject> reply) {
    auto group = std::make_shared<CallGroup>();
    withPlan([this, alive = alive_, group, resolver = resolver_, type, id,
              reply = std::move(reply)](std::optional<Plan> plan) mutable {
        if (!plan.has_value() || !*alive || group->cancelled()) {
            reply(std::unexpected(cancelled()));
            return;
        }
        if (!plan->split) {
            group->add(client_->getMeta(type, id, std::move(reply)));
            return;
        }
        const QList<addons::ResolvableAddon> own = capable(plan->own, u"meta"_s, type, id);
        if (own.isEmpty()) {
            group->add(client_->getMeta(ServerAddons::Global, type, id, std::move(reply)));
            return;
        }
        // Both at once; the server's add-ons come first, as they would on
        // the server, so its answer wins whenever it has one.
        using Answers = Pair<QJsonObject, std::optional<QJsonObject>>;
        auto answers = std::make_shared<Answers>();
        auto finish = [group, answers, reply = std::move(reply)] {
            if (!answers->complete()) {
                return;
            }
            if (group->cancelled()) {
                reply(std::unexpected(cancelled()));
                return;
            }
            Result<QJsonObject>& server = *answers->first;
            if (server) {
                reply(std::move(server));
                return;
            }
            const Result<std::optional<QJsonObject>>& here = *answers->second;
            if (here && here->has_value()) {
                reply(**here);
                return;
            }
            reply(std::move(server));
        };
        auto shared = std::make_shared<decltype(finish)>(std::move(finish));
        group->add(client_->getMeta(ServerAddons::Global, type, id,
                                    [answers, shared](Result<QJsonObject> answer) {
                                        answers->first.emplace(std::move(answer));
                                        (*shared)();
                                    }));
        group->add(resolver.resolveMetaWithCast(
            own, type, id, [answers, shared](Result<std::optional<QJsonObject>> answer) {
                answers->second.emplace(std::move(answer));
                (*shared)();
            }));
    });
    return group;
}

Call AccountBackend::getStreams(const QString& type, const QString& videoId,
                                const StreamRankingInput& ranking, Reply<QJsonObject> reply) {
    auto group = std::make_shared<CallGroup>();
    withPlan([this, alive = alive_, group, resolver = resolver_, type, videoId, ranking,
              reply = std::move(reply)](std::optional<Plan> plan) mutable {
        if (!plan.has_value() || !*alive || group->cancelled()) {
            reply(std::unexpected(cancelled()));
            return;
        }
        if (!plan->split) {
            group->add(client_->getStreams(type, videoId, ranking, std::move(reply)));
            return;
        }
        const QList<addons::ResolvableAddon> own = capable(plan->own, u"stream"_s, type, videoId);
        if (own.isEmpty()) {
            group->add(client_->getStreams(ServerAddons::Global, type, videoId, ranking,
                                           std::move(reply)));
            return;
        }
        using Answers = Pair<QJsonObject, QJsonObject>;
        auto answers = std::make_shared<Answers>();
        auto finish = [group, answers, ranking, reply = std::move(reply)] {
            if (!answers->complete()) {
                return;
            }
            if (group->cancelled()) {
                reply(std::unexpected(cancelled()));
                return;
            }
            Result<QJsonObject>& server = *answers->first;
            if (!server) {
                // Signed in, the server is the one everything depends on:
                // its failure is the request's, as it always was.
                reply(std::move(server));
                return;
            }
            const QJsonObject here = answers->second->value_or(QJsonObject());
            QJsonObject merged{{u"results"_s, joined(*server, here, u"results"_s)},
                               {u"errors"_s, joined(*server, here, u"errors"_s)}};
            // The server held its own sources back and said why; what the own
            // add-ons found still plays.
            if (const QJsonValue notice = server->value(u"notice"_s); notice.isObject()) {
                merged.insert(u"notice"_s, notice);
            }
            // Ranked across every add-on at once, as the server ranks.
            reply(rankStreamResults(std::move(merged), ranking));
        };
        auto shared = std::make_shared<decltype(finish)>(std::move(finish));
        group->add(client_->getStreams(ServerAddons::Global, type, videoId, ranking,
                                       [answers, shared](Result<QJsonObject> answer) {
                                           answers->first.emplace(std::move(answer));
                                           (*shared)();
                                       }));
        group->add(resolver.resolveStreams(own, type, videoId,
                                           [answers, shared](Result<QJsonObject> answer) {
                                               answers->second.emplace(std::move(answer));
                                               (*shared)();
                                           }));
    });
    return group;
}

Call AccountBackend::getSubtitles(const QString& type, const QString& videoId,
                                  const SubtitleQuery& query, Reply<QJsonObject> reply) {
    auto group = std::make_shared<CallGroup>();
    withPlan([this, alive = alive_, group, resolver = resolver_, type, videoId, query,
              reply = std::move(reply)](std::optional<Plan> plan) mutable {
        if (!plan.has_value() || !*alive || group->cancelled()) {
            reply(std::unexpected(cancelled()));
            return;
        }
        if (!plan->split) {
            group->add(client_->getSubtitles(type, videoId, query, std::move(reply)));
            return;
        }
        const QList<addons::ResolvableAddon> own =
            capable(plan->own, u"subtitles"_s, type, videoId);
        if (own.isEmpty()) {
            group->add(client_->getSubtitles(ServerAddons::Global, type, videoId, query,
                                             std::move(reply)));
            return;
        }
        using Answers = Pair<QJsonObject, QJsonObject>;
        auto answers = std::make_shared<Answers>();
        auto finish = [group, answers, reply = std::move(reply)] {
            if (!answers->complete()) {
                return;
            }
            if (group->cancelled()) {
                reply(std::unexpected(cancelled()));
                return;
            }
            Result<QJsonObject>& server = *answers->first;
            if (!server) {
                reply(std::move(server));
                return;
            }
            const QJsonObject here = answers->second->value_or(QJsonObject());
            QJsonObject merged = *server;
            merged.insert(u"results"_s, joined(*server, here, u"results"_s));
            merged.insert(u"errors"_s, joined(*server, here, u"errors"_s));
            reply(std::move(merged));
        };
        auto shared = std::make_shared<decltype(finish)>(std::move(finish));
        group->add(client_->getSubtitles(ServerAddons::Global, type, videoId, query,
                                         [answers, shared](Result<QJsonObject> answer) {
                                             answers->first.emplace(std::move(answer));
                                             (*shared)();
                                         }));
        group->add(resolver.resolveSubtitles(own, type, videoId, query,
                                             [answers, shared](Result<QJsonObject> answer) {
                                                 answers->second.emplace(std::move(answer));
                                                 (*shared)();
                                             }));
    });
    return group;
}

Call AccountBackend::getNextEpisode(const NextEpisodeQuery& query, Reply<QJsonObject> reply) {
    auto group = std::make_shared<CallGroup>();
    withPlan([this, alive = alive_, group, resolver = resolver_, query,
              reply = std::move(reply)](std::optional<Plan> plan) mutable {
        if (!plan.has_value() || !*alive || group->cancelled()) {
            reply(std::unexpected(cancelled()));
            return;
        }
        if (!plan->split) {
            group->add(client_->getNextEpisode(query, std::move(reply)));
            return;
        }
        // The add-on that served the current stream, when it is one of the
        // own add-ons: only this device may ask it for the next stream.
        std::optional<addons::ResolvableAddon> served;
        for (const addons::ResolvableAddon& addon : plan->own) {
            if (!query.addonId.isEmpty() && addon.id == query.addonId) {
                served = addon;
                break;
            }
        }
        NextEpisodeQuery asked = query;
        if (served.has_value()) {
            asked.addonId.clear();
            asked.bingeGroup.clear();
        }
        const QList<addons::ResolvableAddon> own = plan->own;
        group->add(client_->getNextEpisode(
            ServerAddons::Global, asked,
            [group, resolver, query, served, own,
             reply = std::move(reply)](Result<QJsonObject> answer) mutable {
                if (group->cancelled()) {
                    reply(std::unexpected(cancelled()));
                    return;
                }
                if (!answer) {
                    if (!notFound(answer.error()) ||
                        capable(own, u"meta"_s, query.type, query.metaId).isEmpty()) {
                        reply(std::move(answer));
                        return;
                    }
                    // No add-on for everyone knows the title: the own ones
                    // may, and answer the whole question themselves.
                    const Error missing = answer.error();
                    group->add(resolver.resolveNextEpisode(
                        own, query,
                        [missing, reply = std::move(reply)](
                            Result<std::optional<QJsonObject>> next) {
                            if (!next) {
                                reply(std::unexpected(next.error()));
                                return;
                            }
                            if (!next->has_value()) {
                                reply(std::unexpected(missing));
                                return;
                            }
                            reply(std::move(**next));
                        }));
                    return;
                }
                const QJsonValue video = answer->value(u"video"_s);
                const QString nextId = video.toObject().value(u"id"_s).toString();
                if (!served.has_value() || query.bingeGroup.isEmpty() || nextId.isEmpty() ||
                    !addons::supportsResource(served->manifest, u"stream"_s, query.type, nextId)) {
                    reply(std::move(answer));
                    return;
                }
                group->add(resolver.resolveStreams(
                    {*served}, query.type, nextId,
                    [group, video, bingeGroup = query.bingeGroup,
                     reply = std::move(reply)](Result<QJsonObject> streams) {
                        if (group->cancelled()) {
                            reply(std::unexpected(cancelled()));
                            return;
                        }
                        // Best effort: an add-on that fails falls back to the
                        // picker, as it does on the server.
                        const QJsonValue stream = streams ? streamInGroup(*streams, bingeGroup)
                                                          : QJsonValue(QJsonValue::Null);
                        reply(QJsonObject{{u"video"_s, video}, {u"stream"_s, stream}});
                    }));
            }));
    });
    return group;
}

// Everything else is the server's.

Call AccountBackend::getLibrary(Reply<QList<LibraryItem>> reply) {
    return client_->getLibrary(std::move(reply));
}

Call AccountBackend::putLibrary(const QList<LibraryItem>& items,
                                Reply<QList<LibraryItem>> reply) {
    return client_->putLibrary(items, std::move(reply));
}

Call AccountBackend::getWatchStates(Reply<QList<WatchState>> reply) {
    return client_->getWatchStates(std::move(reply));
}

Call AccountBackend::putWatchStates(const QList<WatchState>& states,
                                    Reply<QList<WatchState>> reply) {
    return client_->putWatchStates(states, std::move(reply));
}

Call AccountBackend::getSettings(Reply<SettingsPayload> reply) {
    return client_->getSettings(std::move(reply));
}

Call AccountBackend::putSettings(const QJsonObject& value, qint64 updatedAt,
                                 Reply<SettingsPayload> reply) {
    return client_->putSettings(value, updatedAt, std::move(reply));
}

Call AccountBackend::getCapabilities(Reply<QJsonObject> reply) {
    return client_->getCapabilities(
        [this, alive = alive_, reply = std::move(reply)](Result<QJsonObject> answer) {
            if (*alive && answer) {
                learnCapabilities(*answer);
            }
            reply(std::move(answer));
        });
}

Call AccountBackend::searchPeople(const QString& query, Reply<QJsonObject> reply) {
    return client_->searchPeople(query, std::move(reply));
}

Call AccountBackend::getPerson(qint64 tmdbId, Reply<QJsonObject> reply) {
    return client_->getPerson(tmdbId, std::move(reply));
}

Call AccountBackend::lookup(const QString& source, const QString& id, Reply<QJsonObject> reply) {
    return client_->lookup(source, id, std::move(reply));
}

}  // namespace halo::core
