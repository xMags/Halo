#pragma once

#include "auth/SessionManager.h"
#include "sync/CatalogCache.h"
#include "sync/Repositories.h"
#include "sync/SyncedSettings.h"
#include "sync/WatchOutbox.h"

#include <QObject>
#include <QSettings>

namespace halo::app {

/// The account's data, in one place: the repositories and caches the pages
/// read, started when someone signs in and forgotten when they sign out so
/// that nothing one account loaded can show under another. Progress left
/// unsent by an earlier run goes out as soon as the app is signed in.
/// GUI thread only.
class AppData : public QObject {
    Q_OBJECT

public:
    /// `manager` and `settings` outlive this object.
    AppData(core::SessionManager& manager, QSettings& settings, QObject* parent = nullptr);

    [[nodiscard]] core::SessionManager& session() noexcept { return manager_; }
    /// The account's client, for what only an account has; null without one.
    [[nodiscard]] core::HaloClient* client() { return manager_.client(); }
    /// What answers the pages: the account's client, or the device's own
    /// backend without an account; null while neither is in use.
    [[nodiscard]] core::Backend* backend() { return manager_.backend(); }

    core::LibraryRepository library;
    core::WatchStateRepository watchStates;
    core::AddonRepository addons;
    core::CapabilitiesRepository capabilities;
    core::SyncedSettings settings;
    core::MetaCache metas;
    core::CatalogCache catalogs;
    core::WatchOutbox outbox;

    /// Reads everything again, as when data reached the backend from elsewhere
    /// (this PC's data moved into the account).
    void reload();

    /// Reports watch progress through the outbox: staged on this PC first,
    /// everything staged is sent, and only what the server accepted is
    /// removed. The server's list replaces ours.
    void reportWatchStates(const QList<core::WatchState>& states);

signals:
    /// The account is going away (signed out, or ended by the server), sent
    /// while its client still works and before any of its data is
    /// forgotten: playback stops here and reports its last position to that
    /// account, never into the next account's outbox.
    void accountEnding();

private:
    void start();
    /// Forgets the account's data; its unsent progress too when
    /// `sessionEnded` (a session that was signed in ended), and not when a
    /// start found no session it could use: a session the credential store
    /// could not read is kept for the next start, and so is its progress.
    void stop(bool sessionEnded);
    /// Says `accountEnding` once per session: as the session starts to end
    /// when the manager says so, or at the latest as its data is forgotten.
    void announceEnding();
    /// Once the session knows its account: progress kept for another account
    /// is dropped, and what is kept from now on is this account's.
    void claimOutbox();
    /// Whether the staged progress may go out: it belongs to this account,
    /// or to no account known (rows from an earlier build).
    [[nodiscard]] bool outboxIsOurs() const;

    core::SessionManager& manager_;
    /// The manager's state as last seen, to tell how a state was reached.
    core::SessionManager::State last_ = core::SessionManager::State::Starting;
    /// Whether this session's `accountEnding` has been said.
    bool endingAnnounced_ = false;
};

}  // namespace halo::app
