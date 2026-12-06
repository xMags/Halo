#include "sync/WatchOutbox.h"

#include "api/Codec.h"
#include "error/Error.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <cmath>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

constexpr auto kKey = "outbox/watchStates";
/// The longest name the server takes, in UTF-16 units as it counts them.
constexpr qsizetype kMaxNameLength = 512;

Q_LOGGING_CATEGORY(lcOutbox, "halo.outbox")

/// The server will never take this body, however often it is sent.
bool refusedOutright(const Error& error) {
    return error.kind == ErrorKind::ServerStatus &&
           (error.status == 400 || error.status == 413 || error.status == 422);
}

double nonNegative(double seconds) {
    return std::isfinite(seconds) && seconds > 0.0 ? seconds : 0.0;
}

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

WatchState WatchOutbox::uploadable(WatchState state) {
    state.positionSec = nonNegative(state.positionSec);
    state.durationSec = nonNegative(state.durationSec);
    if (state.name.has_value()) {
        QString name = state.name->trimmed();
        if (name.size() > kMaxNameLength) {
            // Never half a surrogate pair.
            const qsizetype cut =
                name.at(kMaxNameLength - 1).isHighSurrogate() ? kMaxNameLength - 1 : kMaxNameLength;
            name.truncate(cut);
        }
        state.name = name.isEmpty() ? std::nullopt : std::optional(name);
    }
    if (state.poster.has_value()) {
        const QUrl poster(*state.poster, QUrl::StrictMode);
        const QString scheme = poster.scheme().toLower();
        const bool web = poster.isValid() && !poster.host().isEmpty() &&
                         (scheme == u"http"_s || scheme == u"https"_s);
        if (!web) {
            state.poster.reset();
        }
    }
    return state;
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
    QList<WatchState> staged = pending();
    // Rows staged by an older build may hold values the server refuses.
    for (WatchState& state : staged) {
        state = uploadable(std::move(state));
    }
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
                if (refusedOutright(answer.error())) {
                    qCWarning(lcOutbox)
                        << "the server refused" << staged.size()
                        << "watch rows; they are dropped:" << describe(answer.error());
                    settle(staged);
                }
                reply(std::unexpected(std::move(answer.error())));
                return;
            }
            settle(staged);
            reply(std::optional<QList<WatchState>>(std::move(*answer)));
        });
}

}  // namespace halo::core
