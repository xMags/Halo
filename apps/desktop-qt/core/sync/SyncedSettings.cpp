#include "sync/SyncedSettings.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QTimer>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

constexpr auto kMirrorKey = "mirror/settings";

}  // namespace

SyncedSettings::SyncedSettings(QSettings& settings, ClientSource client, Clock now, QObject* parent)
    : QObject(parent),
      settings_(settings),
      client_(std::move(client)),
      now_(now ? std::move(now) : Clock([] { return QDateTime::currentMSecsSinceEpoch(); })) {}

std::optional<SettingsPayload> SyncedSettings::mirror() const {
    const QJsonObject saved =
        QJsonDocument::fromJson(settings_.value(QString::fromLatin1(kMirrorKey)).toByteArray())
            .object();
    if (!saved.value(u"value"_s).isObject() || !saved.value(u"updatedAt"_s).isDouble()) {
        return std::nullopt;
    }
    return SettingsPayload{saved.value(u"value"_s).toObject(),
                           static_cast<qint64>(saved.value(u"updatedAt"_s).toDouble())};
}

void SyncedSettings::remember(const SettingsPayload& payload) {
    // The copy follows the newest answer the server gave, whether or not a
    // newer unsaved change is on screen: a late answer never takes it back,
    // and a save the server took is not forgotten when the next one fails.
    if (const auto saved = mirror(); saved.has_value() && saved->updatedAt > payload.updatedAt) {
        return;
    }
    const QJsonObject saved{{u"value"_s, payload.value},
                            {u"updatedAt"_s, static_cast<double>(payload.updatedAt)}};
    settings_.setValue(QString::fromLatin1(kMirrorKey),
                       QJsonDocument(saved).toJson(QJsonDocument::Compact));
}

void SyncedSettings::settle(bool loaded) {
    if (loaded_ == loaded) {
        return;
    }
    loaded_ = loaded;
    emit loadedChanged();
}

void SyncedSettings::load() {
    read(false);
}

void SyncedSettings::read(bool afterFailedSave) {
    HaloClient* const client = client_();
    const quint64 generation = generation_;
    const quint64 turn = saveTurn_;
    // After a refused save the unsaved value gives way, unless another save
    // is on its way or has come back since this read was sent: that save's
    // answer settles the value instead.
    const auto replaces = [this, afterFailedSave, turn](qint64 updatedAt) {
        if (!payload_.has_value()) {
            return true;
        }
        return afterFailedSave ? saving_ == 0 && saveTurn_ == turn
                               : payload_->updatedAt <= updatedAt;
    };
    const auto fallBack = [this, generation, replaces] {
        if (generation != generation_) {
            return;
        }
        if (const auto saved = mirror(); saved.has_value() && replaces(saved->updatedAt)) {
            payload_ = saved;
            emit changed();
        }
        settle(true);
    };
    if (client == nullptr) {
        QTimer::singleShot(0, this, fallBack);
        return;
    }
    static_cast<void>(
        client->getSettings([this, generation, fallBack, replaces](Result<SettingsPayload> answer) {
            if (generation != generation_) {
                return;
            }
            if (!answer) {
                fallBack();
                return;
            }
            // A newer local write is never rolled back by an older read, on
            // screen or in the copy kept for a start without the server.
            remember(*answer);
            if (replaces(answer->updatedAt)) {
                payload_ = std::move(*answer);
                emit changed();
            }
            settle(true);
        }));
}

void SyncedSettings::update(const QJsonObject& patch, Reply<std::monostate> reply) {
    HaloClient* const client = client_();
    if (!payload_.has_value() || client == nullptr) {
        QTimer::singleShot(0, this, [reply = std::move(reply)] {
            reply(
                std::unexpected(Error{ErrorKind::Unsupported, u"Settings have not loaded yet."_s}));
        });
        return;
    }
    QJsonObject merged = payload_->value;
    for (auto it = patch.begin(); it != patch.end(); ++it) {
        if (it.value().isNull() || it.value().isUndefined()) {
            merged.remove(it.key());
        } else {
            merged.insert(it.key(), it.value());
        }
    }
    payload_ = SettingsPayload{merged, now_()};
    emit changed();

    const quint64 generation = generation_;
    ++saving_;
    ++saveTurn_;
    static_cast<void>(client->putSettings(
        merged, now_(),
        [this, generation, reply = std::move(reply)](Result<SettingsPayload> answer) {
            // An answer for an account that is no longer the active one is not
            // this session's settings.
            if (generation != generation_) {
                reply(std::monostate{});
                return;
            }
            --saving_;
            if (!answer) {
                // Server truth rather than a rollback: restoring a snapshot
                // could clobber another in-flight update.
                read(true);
                reply(std::unexpected(std::move(answer.error())));
                return;
            }
            ++saveTurn_;
            // A newer optimistic write may already be in place; never let an
            // older server echo roll it back, nor the copy kept offline.
            remember(*answer);
            if (!payload_.has_value() || payload_->updatedAt <= answer->updatedAt) {
                payload_ = std::move(*answer);
                emit changed();
            }
            reply(std::monostate{});
        }));
}

void SyncedSettings::reset() {
    ++generation_;
    saving_ = 0;
    settings_.remove(QString::fromLatin1(kMirrorKey));
    payload_.reset();
    const bool wasLoaded = std::exchange(loaded_, false);
    emit changed();
    if (wasLoaded) {
        emit loadedChanged();
    }
}

}  // namespace halo::core
