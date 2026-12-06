#pragma once

#include "api/HaloClient.h"
#include "api/Types.h"
#include "sync/ClientSource.h"

#include <QJsonObject>
#include <QObject>
#include <QSettings>

#include <functional>
#include <optional>
#include <variant>

namespace halo::core {

/// The account's synced preferences, last write wins by `updatedAt`, with a
/// local mirror so the player can honour them when the server is
/// unreachable. The same rules as the retired Tauri client's `src/settings/syncedSettings.ts`.
///
/// A save replaces the whole settings document, so a patch must land on
/// settings that were really read (from the server or the mirror): patching
/// an empty base would send one field as the whole document and wipe every
/// other setting. With nothing read yet an update fails instead.
///
/// The mirror belongs to one account: `reset` clears it on every change of
/// account, and a read or save still in flight for the previous account
/// cannot land in the new one. GUI thread only.
class SyncedSettings : public QObject {
    Q_OBJECT

public:
    using Clock = std::function<qint64()>;

    /// `settings` outlives this object.
    SyncedSettings(QSettings& settings, ClientSource client, Clock now = nullptr,
                   QObject* parent = nullptr);

    /// The settings as last read or written; empty until they are known.
    [[nodiscard]] QJsonObject value() const {
        return payload_.has_value() ? payload_->value : QJsonObject();
    }
    [[nodiscard]] std::optional<SettingsPayload> payload() const { return payload_; }
    /// True once the read has settled (server, mirror, or failure). Gate flows
    /// that must not start from defaults on it.
    [[nodiscard]] bool loaded() const noexcept { return loaded_; }

    /// Reads from the server; on failure falls back to the mirror, and with
    /// none leaves the settings unknown.
    void load();

    /// Merges `patch` into the settings, saves them and answers with what was
    /// saved. A `null` in the patch clears that preference. The merge is
    /// visible at once, so quick successive updates build on each other. Fails
    /// when the settings were never read. A save that fails reads the server
    /// again and takes what it holds (or the mirror, when it cannot be
    /// reached) over the change that was not saved, once no other save is
    /// still on its way.

    void update(const QJsonObject& patch, Reply<std::monostate> reply);

    /// Forgets everything: the account changed.
    void reset();

signals:
    void changed();
    void loadedChanged();

private:
    /// Reads from the server. `afterFailedSave` takes the answer even over a
    /// newer local value: that value is what the server refused.
    void read(bool afterFailedSave);
    /// Keeps `payload` as the copy for a start without the server, unless
    /// the copy is already newer.
    void remember(const SettingsPayload& payload);
    [[nodiscard]] std::optional<SettingsPayload> mirror() const;
    void settle(bool loaded);

    QSettings& settings_;
    ClientSource client_;
    Clock now_;
    std::optional<SettingsPayload> payload_;
    bool loaded_ = false;
    /// Bumped on every change of account, so an answer for the previous one is dropped.
    quint64 generation_ = 0;
    /// Saves sent and not yet answered.
    int saving_ = 0;
    /// Moves on whenever a save is sent or accepted. A re-read after a
    /// refused save answers with what the server held when it was asked; once
    /// a save has gone out or come back since, that answer may be older than
    /// what is shown, and it gives way.
    quint64 saveTurn_ = 0;
};

}  // namespace halo::core
