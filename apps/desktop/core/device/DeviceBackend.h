#pragma once

#include "addons/AddonResolver.h"
#include "api/Backend.h"
#include "device/DeviceStore.h"
#include "people/PeopleAnswers.h"
#include "people/TmdbClient.h"

#include <QHash>
#include <QSet>
#include <QString>

#include <deque>
#include <functional>
#include <memory>

namespace halo::core::device {

/// Halo's backend for someone using it without an account: the contract
/// `HaloClient` offers, answered on this PC. Add-ons are asked directly
/// through `AddonResolver` (the rules the API server runs), and the add-on
/// list, library, watch history and settings are kept in `DeviceStore` with
/// the server's validation and newest-wins rules. Failures carry the status
/// the server would answer, with its `{"error": ...}` body as the message,
/// so pages cannot tell the two apart. There are no global add-ons and no
/// magnets on a device.
///
/// Changes to the add-on list run one at a time, each starting from what the
/// one before it left: installing waits on the network, and two installs
/// must not each start from the same list. The other documents change in
/// one step on the GUI thread, so overlapping progress reports cannot lose
/// one another.
///
/// The same contract as `DeviceBackend` in `packages/core/src/device`. The
/// store must be open. GUI thread only.
class DeviceBackend final : public Backend {
public:
    struct Options {
        /// Outlives the backend.
        DeviceStore* store = nullptr;
        std::shared_ptr<HttpTransport> transport;
        int timeoutMilliseconds = addons::AddonResolver::kDefaultTimeoutMilliseconds;
        /// Unix milliseconds; defaults to the system clock.
        std::function<qint64()> now;
        /// New add-on ids; defaults to random UUIDs.
        std::function<QString()> newId;
        /// The viewer's own TMDB key, for people search, person pages and id
        /// lookups (the server answers those with its own token). Asked on
        /// each call, so a key saved or removed applies at once; nothing
        /// turns the features off.
        std::function<std::optional<people::TmdbCredential>()> tmdbCredential;
        /// Told when TMDB refuses the key (401), which turns the features off
        /// until another key is saved.
        std::function<void(const people::TmdbCredential&)> onTmdbRefused;
    };

    explicit DeviceBackend(Options options);
    ~DeviceBackend() override;

    Call getAddons(Reply<AddonsResponse> reply) override;
    Call putAddons(const QStringList& transportUrls, Reply<QList<AddonEntry>> reply) override;
    Call patchAddon(const QString& addonId, bool hideCatalogs, Reply<std::monostate> reply) override;

    Call getCatalog(const QString& addonId, const QString& type, const QString& id,
                    const QMap<QString, QString>& extra, Reply<QJsonObject> reply) override;
    Call getMeta(const QString& type, const QString& id, Reply<QJsonObject> reply) override;
    Call getStreams(const QString& type, const QString& videoId, const StreamRankingInput& ranking,
                    Reply<QJsonObject> reply) override;
    Call getNextEpisode(const NextEpisodeQuery& query, Reply<QJsonObject> reply) override;
    Call getSubtitles(const QString& type, const QString& videoId, const SubtitleQuery& query,
                      Reply<QJsonObject> reply) override;

    Call getLibrary(Reply<QList<LibraryItem>> reply) override;
    Call putLibrary(const QList<LibraryItem>& items, Reply<QList<LibraryItem>> reply) override;
    Call getWatchStates(Reply<QList<WatchState>> reply) override;
    Call putWatchStates(const QList<WatchState>& states, Reply<QList<WatchState>> reply) override;
    Call getSettings(Reply<SettingsPayload> reply) override;
    Call putSettings(const QJsonObject& value, qint64 updatedAt,
                     Reply<SettingsPayload> reply) override;

    Call getCapabilities(Reply<QJsonObject> reply) override;
    Call searchPeople(const QString& query, Reply<QJsonObject> reply) override;
    Call getPerson(qint64 tmdbId, Reply<QJsonObject> reply) override;
    Call lookup(const QString& source, const QString& id, Reply<QJsonObject> reply) override;

    /// Every stored history row, removal tombstones included: what a move
    /// into an account sends, so a removal made here outlasts the account's
    /// older copy.
    [[nodiscard]] Result<QList<WatchState>> storedWatchStates() const;
    [[nodiscard]] Result<QList<LibraryItem>> storedLibrary() const;
    [[nodiscard]] Result<SettingsPayload> storedSettings() const;
    /// The add-on list as stored: each entry's URL, manifest and whether its
    /// catalogs are hidden.
    [[nodiscard]] Result<QList<AddonEntry>> storedAddons() const;

private:
    struct StoredAddon {
        QString id;
        QString transportUrl;
        QJsonObject manifest;
        bool hideCatalogs = false;
        qint64 addedAt = 0;
    };

    [[nodiscard]] Result<QList<StoredAddon>> readAddons() const;
    [[nodiscard]] Result<std::monostate> writeAddons(const QList<StoredAddon>& addons);
    /// The add-ons asked for titles, streams and subtitles: all installed,
    /// less those the viewer turned off and those another one provides.
    [[nodiscard]] Result<QList<addons::ResolvableAddon>> resolvable() const;
    [[nodiscard]] static AddonEntry toEntry(const StoredAddon& addon, int position);
    /// Ids of the add-ons the viewer turned off; none when settings cannot be read.
    [[nodiscard]] QSet<QString> turnedOffIds() const;
    /// Each stored add-on another one in use provides, mapped to that one's id.
    [[nodiscard]] static QHash<QString, QString> providedIn(const QList<StoredAddon>& stored,
                                                           const QSet<QString>& off);

    /// The client for the saved key, or null when there is none or TMDB
    /// refused it.
    [[nodiscard]] const people::TmdbClient* tmdbClient();
    /// The route's answer as the server would give it: its body on 200,
    /// else the same error.
    Call peopleCall(const std::function<void(const people::TmdbClient&, people::AnswerReply)>& answer,
                    Reply<QJsonObject> reply);

    /// Runs `task` once every add-on change before it has finished; it calls
    /// the function it is given when it has.
    void exclusive(std::function<void(std::function<void()> done)> task);
    void runNextAddonTask();

    DeviceStore* store_;
    addons::AddonResolver resolver_;
    std::function<qint64()> now_;
    std::function<QString()> newId_;
    std::function<std::optional<people::TmdbCredential>()> tmdbCredential_;
    std::function<void(const people::TmdbCredential&)> onTmdbRefused_;
    /// One client per key, so its caches live as long as the key does.
    std::optional<std::pair<QString, people::TmdbClient>> tmdb_;
    /// The key TMDB refused, until another one is saved.
    QString refusedKey_;
    std::shared_ptr<HttpTransport> transport_;
    std::deque<std::function<void(std::function<void()>)>> addonQueue_;
    bool addonBusy_ = false;
    /// Lets a queued change see whether the backend is still there.
    std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

}  // namespace halo::core::device
