#include "sync/CatalogCache.h"

#include <QDateTime>
#include <QTimer>

#include <utility>

namespace halo::core {

namespace {
using Qt::Literals::StringLiterals::operator""_s;
}

QString CatalogRequest::key() const {
    QString text = addonId + u'\n' + type + u'\n' + id;
    for (auto it = extra.cbegin(); it != extra.cend(); ++it) {
        text += u'\n' + it.key() + u'=' + it.value();
    }
    return text;
}

CatalogCache::CatalogCache(ClientSource client, Clock now, QObject* parent)
    : QObject(parent),
      client_(std::move(client)),
      now_(now ? std::move(now) : Clock([] { return QDateTime::currentMSecsSinceEpoch(); })) {}

std::optional<QJsonArray> CatalogCache::cached(const CatalogRequest& request) const {
    const auto found = entries_.constFind(request.key());
    if (found == entries_.constEnd() || now_() - found->at >= kLifetimeMilliseconds) {
        return std::nullopt;
    }
    return found->metas;
}

bool CatalogCache::pending(const CatalogRequest& request) const {
    return inFlight_.contains(request.key());
}

bool CatalogCache::failed(const CatalogRequest& request) const {
    return failures_.contains(request.key());
}

void CatalogCache::get(const CatalogRequest& request, Reply<QJsonArray> reply) {
    const QString key = request.key();
    if (const auto fresh = cached(request)) {
        QTimer::singleShot(0, this, [reply = std::move(reply), metas = *fresh] { reply(metas); });
        return;
    }
    if (auto waiting = inFlight_.find(key); waiting != inFlight_.end()) {
        waiting->append(std::move(reply));
        return;
    }
    HaloClient* const client = client_();
    if (client == nullptr) {
        QTimer::singleShot(0, this, [reply = std::move(reply)] {
            reply(std::unexpected(Error{ErrorKind::Unauthorized, u"not signed in"_s}));
        });
        return;
    }
    inFlight_.insert(key, {std::move(reply)});
    failures_.remove(key);
    const quint64 generation = generation_;
    static_cast<void>(
        client->getCatalog(request.addonId, request.type, request.id, request.extra,
                           [this, key, generation](Result<QJsonObject> answer) {
                               if (generation != generation_) {
                                   return;
                               }
                               const QList<Reply<QJsonArray>> waiting = inFlight_.take(key);
                               Result<QJsonArray> result =
                                   answer ? Result<QJsonArray>(answer->value(u"metas"_s).toArray())
                                          : std::unexpected(std::move(answer.error()));
                               if (result) {
                                   if (!entries_.contains(key)) {
                                       order_.push_back(key);
                                   }
                                   entries_.insert(key, {*result, now_()});
                                   while (entries_.size() > kMaxEntries) {
                                       entries_.remove(order_.front());
                                       order_.pop_front();
                                   }
                               } else {
                                   failures_.insert(key, result.error().message);
                               }
                               emit changed();
                               for (const Reply<QJsonArray>& waiter : waiting) {
                                   waiter(result);
                               }
                           }));
}

void CatalogCache::page(const CatalogRequest& request, qsizetype skip, Reply<QJsonArray> reply) {
    HaloClient* const client = client_();
    if (client == nullptr) {
        QTimer::singleShot(0, this, [reply = std::move(reply)] {
            reply(std::unexpected(Error{ErrorKind::Unauthorized, u"not signed in"_s}));
        });
        return;
    }
    QMap<QString, QString> extra = request.extra;
    extra.insert(u"skip"_s, QString::number(skip));
    const quint64 generation = generation_;
    static_cast<void>(client->getCatalog(
        request.addonId, request.type, request.id, extra,
        [this, generation, reply = std::move(reply)](Result<QJsonObject> answer) {
            if (generation != generation_) {
                return;
            }
            reply(answer ? Result<QJsonArray>(answer->value(u"metas"_s).toArray())
                         : std::unexpected(std::move(answer.error())));
        }));
}

void CatalogCache::reset() {
    ++generation_;
    entries_.clear();
    failures_.clear();
    order_.clear();
    // Everyone still waiting is told, so nothing waits for good on an answer
    // the generation will now drop.
    const auto waiting = std::exchange(inFlight_, {});
    QTimer::singleShot(0, this, [waiting] {
        for (const QList<Reply<QJsonArray>>& replies : waiting) {
            for (const Reply<QJsonArray>& reply : replies) {
                reply(std::unexpected(Error{ErrorKind::Cancelled, u"cancelled"_s}));
            }
        }
    });
    emit changed();
}

}  // namespace halo::core
