#include "sync/WatchOutbox.h"

#include "api/Codec.h"
#include "error/Error.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTimer>

#include <algorithm>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

constexpr auto kKey = "outbox/watchStates";

class SettledCall final : public HttpCall {
public:
    void cancel() override {}
};

}  // namespace

WatchOutbox::WatchOutbox(QSettings& settings) : settings_(settings) {}

QList<WatchState> WatchOutbox::mergePending(const QList<WatchState>& pending,
                                            const QList<WatchState>& incoming) {
    QHash<QString, WatchState> byVideo;
    for (const WatchState& state : pending) {
        byVideo.insert(state.videoId, state);
    }
    for (const WatchState& state : incoming) {
        const auto existing = byVideo.constFind(state.videoId);
        if (existing == byVideo.constEnd() || state.updatedAt > existing->updatedAt) {
            byVideo.insert(state.videoId, state);
        }
    }
    QList<WatchState> merged = byVideo.values();
    // Oldest first, the video id breaking ties so the order never depends on hashing.
    std::ranges::sort(merged, [](const WatchState& a, const WatchState& b) {
        return a.updatedAt != b.updatedAt ? a.updatedAt < b.updatedAt : a.videoId < b.videoId;
    });
    if (merged.size() > kMaxPending) {
        merged.remove(0, merged.size() - kMaxPending);
    }
    return merged;
}

QList<WatchState> WatchOutbox::withoutSettled(const QList<WatchState>& pending,
                                              const QList<WatchState>& sent) {
    QHash<QString, qint64> sentAt;
    for (const WatchState& state : sent) {
        sentAt.insert(state.videoId, state.updatedAt);
    }
    QList<WatchState> kept;
    for (const WatchState& state : pending) {
        const auto at = sentAt.constFind(state.videoId);
        if (at == sentAt.constEnd() || state.updatedAt > *at) {
            kept.append(state);
        }
    }
    return kept;
}

QList<WatchState> WatchOutbox::pending() const {
    const QJsonDocument document =
        QJsonDocument::fromJson(settings_.value(QString::fromLatin1(kKey)).toByteArray());
    QList<WatchState> states;
    for (const QJsonValue& value : document.array()) {
        // A row is kept only if it is well-formed: a damaged store stages nothing.
        const QJsonObject row = value.toObject();
        if (!row.value(u"videoId"_s).isString() || !row.value(u"itemId"_s).isString() ||
            !row.value(u"updatedAt"_s).isDouble()) {
            continue;
        }
        if (auto state = readWatchState(row)) {
            states.append(std::move(*state));
        }
    }
    return states;
}

void WatchOutbox::write(const QList<WatchState>& states) {
    if (states.isEmpty()) {
        settings_.remove(QString::fromLatin1(kKey));
        return;
    }
    QJsonArray rows;
    for (const WatchState& state : states) {
        rows.append(writeWatchState(state));
    }
    settings_.setValue(QString::fromLatin1(kKey),
                       QJsonDocument(rows).toJson(QJsonDocument::Compact));
}

void WatchOutbox::stage(const QList<WatchState>& states) {
    if (states.isEmpty()) {
        return;
    }
    write(mergePending(pending(), states));
}

void WatchOutbox::settle(const QList<WatchState>& sent) {
    write(withoutSettled(pending(), sent));
}

void WatchOutbox::clear() {
    ++epoch_;
    write({});
}

Call WatchOutbox::report(HaloClient& client, const QList<WatchState>& states,
                         Reply<std::optional<QList<WatchState>>> reply) {
    stage(states);
    const QList<WatchState> staged = pending();
    if (staged.isEmpty()) {
        QTimer::singleShot(
            0, [reply = std::move(reply)] { reply(std::optional<QList<WatchState>>()); });
        return std::make_shared<SettledCall>();
    }
    const quint64 epoch = epoch_;
    return client.putWatchStates(
        staged, [this, staged, epoch, reply = std::move(reply)](Result<QList<WatchState>> answer) {
            if (epoch != epoch_) {
                reply(std::unexpected(Error{ErrorKind::Cancelled, u"cancelled"_s}));
                return;
            }
            if (!answer) {
                reply(std::unexpected(std::move(answer.error())));
                return;
            }
            settle(staged);
            reply(std::optional<QList<WatchState>>(std::move(*answer)));
        });
}

}  // namespace halo::core
