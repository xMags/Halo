#pragma once

#include "addons/AddonResolver.h"
#include "api/Backend.h"
#include "api/HaloClient.h"
#include "net/HttpTransport.h"

#include <QList>
#include <QSet>
#include <QString>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace halo::core {

/// Halo's backend for a signed-in account: the server answers everything,
/// except that the account's own add-ons are asked from this device, over
/// the viewer's own connection, and never by the server.
///
/// The server keeps the add-on list, so it follows the account to other
/// devices. For catalogs, title pages, streams, subtitles and the next
/// episode, the server is asked about the add-ons for everyone only
/// (`ServerAddons::Global`) and this device asks the account's own through
/// `AddonResolver`, with the rules the server would have run over both:
/// - streams and subtitles: both at once, the server's add-ons first, the
///   streams ranked together by the one shared rule;
/// - a title page: the server's answer wins, the own add-ons' only when no
///   add-on for everyone knows the title;
/// - the next episode: found by the server, the matching stream asked of
///   the own add-on that served the current one.
/// A personal copy of an add-on for everyone is never asked here: the
/// server's copy stands in for it, as it does on the server.
///
/// It splits only for a server whose capabilities name `ownAddonsOnDevice`;
/// any other server is asked for everything, as before. Until both the
/// capabilities and the add-on list are known it is also asked for
/// everything, so an own add-on is never left out.
///
/// The add-on list is the one the server last answered through this
/// backend; saving a list forgets it until the next answer. GUI thread only.
class AccountBackend final : public Backend {
public:
    struct Options {
        /// Outlives the backend.
        HaloClient* client = nullptr;
        std::shared_ptr<HttpTransport> transport;
        int timeoutMilliseconds = addons::AddonResolver::kDefaultTimeoutMilliseconds;
        /// Unix milliseconds; defaults to the system clock.
        std::function<qint64()> now;
    };

    explicit AccountBackend(Options options);
    ~AccountBackend() override;

    /// The add-ons the viewer turned off (see addons/TurnedOffAddons.h): their
    /// own among them are no longer asked here. The server leaves out the
    /// ones for everyone itself.
    void setTurnedOffAddons(QSet<QString> ids);
    AccountBackend(const AccountBackend&) = delete;
    AccountBackend& operator=(const AccountBackend&) = delete;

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

    /// The own add-ons this device asks, from a list the server answered:
    /// every own entry with an address, except personal copies of add-ons
    /// for everyone.
    [[nodiscard]] static QList<addons::ResolvableAddon> askedHere(const AddonsResponse& addons);

private:
    /// How one resolution request is split.
    struct Plan {
        /// False: the server is asked for everything.
        bool split = false;
        /// The own add-ons this device asks, when split.
        QList<addons::ResolvableAddon> own;
    };
    /// Called with nothing when the backend is gone before the plan is known.
    using PlanReady = std::function<void(std::optional<Plan>)>;

    /// Calls `ready` with the plan, at once when both facts are known, else
    /// once they have been asked for. Never answers inside this call's
    /// caller when it has to wait.
    void withPlan(PlanReady ready);
    void startLearning();
    void learnCapabilities(const QJsonObject& capabilities);
    void learnAddons(const AddonsResponse& addons, quint64 generation);
    void finishLearning();
    [[nodiscard]] Plan currentPlan() const;

    HaloClient* client_;
    addons::AddonResolver resolver_;
    /// Whether the server honours `ownAddons=device`; unknown until asked.
    std::optional<bool> serverSplits_;
    /// The own add-ons asked here; unknown until the server lists them.
    std::optional<QList<addons::ResolvableAddon>> own_;
    QSet<QString> turnedOff_;
    /// Bumped when a saved list makes the known one stale, so an answer to
    /// an older request cannot bring it back.
    quint64 listGeneration_ = 0;
    bool learning_ = false;
    std::vector<PlanReady> waiting_;
    /// Shared with callbacks, which run only while it is true.
    std::shared_ptr<bool> alive_;
};

}  // namespace halo::core
