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
constexpr auto kOwnerKey = "outbox/owner";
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
    settings_.remove(QString::fromLatin1(kOwnerKey));
}

QString WatchOutbox::owner() const {
    return settings_.value(QString::fromLatin1(kOwnerKey)).toString();
}

void WatchOutbox::setOwner(const QString& owner) {
    if (owner.isEmpty()) {
        settings_.remove(QString::fromLatin1(kOwnerKey));
        return;
    }
    settings_.setValue(QString::fromLatin1(kOwnerKey), owner);
}

/// One report: the batches still to send, and what the sent ones came to.
struct WatchOutbox::Sending {
    ClientSource client;
    quint64 epoch = 0;
    /// Still to send, in order. A refused batch comes back as its halves.
    QList<QList<WatchState>> batches;
    /// The server's answer to the last batch it accepted.
    std::optional<QList<WatchState>> answer;
    /// Why the last refused row was refused, for a report where every row was.
    std::optional<Error> refusal;
    Reply<std::optional<QList<WatchState>>> reply;
    /// The request in flight. Not owned: the request owns this report, so
    /// the report lives as long as something is still coming for it.
    std::weak_ptr<HttpCall> current;
    bool cancelled = false;
};

class WatchOutbox::SendingCall final : public HttpCall {
public:
    explicit SendingCall(std::shared_ptr<Sending> sending) : sending_(std::move(sending)) {}

    void cancel() override {
        sending_->cancelled = true;
        if (const Call current = sending_->current.lock()) {
            current->cancel();
        }
    }

private:
    std::shared_ptr<Sending> sending_;
};

Call WatchOutbox::report(ClientSource client, const QList<WatchState>& states,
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
    auto sending = std::make_shared<Sending>();
    sending->client = std::move(client);
    sending->epoch = epoch_;
    sending->batches.append(std::move(staged));
    sending->reply = std::move(reply);
    sendNext(sending);
    return std::make_shared<SendingCall>(sending);
}

void WatchOutbox::sendNext(const std::shared_ptr<Sending>& sending) {
    // The rows belong to the account they were staged under.
    HaloClient* const client = sending->client ? sending->client() : nullptr;
    if (sending->cancelled || sending->epoch != epoch_ || client == nullptr) {
        // Answered from the event loop, like every reply.
        QTimer::singleShot(0, [sending] {
            sending->reply(std::unexpected(Error{ErrorKind::Cancelled, u"cancelled"_s}));
        });
        return;
    }
    if (sending->batches.isEmpty()) {
        if (sending->answer.has_value()) {
            sending->reply(std::move(sending->answer));
        } else {
            sending->reply(std::unexpected(sending->refusal.value_or(
                Error{ErrorKind::ServerStatus, u"the server refused every row"_s})));
        }
        return;
    }
    const QList<WatchState> batch = sending->batches.takeFirst();
    sending->current = client->putWatchStates(
        batch, [this, sending, batch](Result<QList<WatchState>> answer) {
            if (sending->cancelled || sending->epoch != epoch_) {
                sending->reply(std::unexpected(Error{ErrorKind::Cancelled, u"cancelled"_s}));
                return;
            }
            if (answer) {
                settle(batch);
                sending->answer = std::move(*answer);
                sendNext(sending);
                return;
            }
            if (!refusedOutright(answer.error())) {
                // Worth sending again later: what is left stays staged.
                sending->reply(std::unexpected(std::move(answer.error())));
                return;
            }
            if (batch.size() == 1) {
                qCWarning(lcOutbox) << "the server refused the watch row for"
                                    << batch.front().videoId
                                    << "; it is dropped:" << describe(answer.error());
                settle(batch);
                sending->refusal = std::move(answer.error());
            } else {
                // Which rows does it refuse? Each half is tried on its own.
                const qsizetype half = batch.size() / 2;
                sending->batches.prepend(batch.mid(half));
                sending->batches.prepend(batch.first(half));
            }
            sendNext(sending);
        });
}

}  // namespace halo::core
