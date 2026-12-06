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
    [[nodiscard]] core::HaloClient* client() { return manager_.client(); }

    core::LibraryRepository library;
    core::WatchStateRepository watchStates;
    core::AddonRepository addons;
    core::CapabilitiesRepository capabilities;
    core::SyncedSettings settings;
    core::MetaCache metas;
    core::CatalogCache catalogs;
    core::WatchOutbox outbox;

    /// Reports watch progress through the outbox: staged on this PC first,
    /// everything staged is sent, and only what the server accepted is
    /// removed. The server's list replaces ours.
    void reportWatchStates(const QList<core::WatchState>& states);

signals:
    /// The account is going away (signed out, or ended by the server), sent
    /// before any of its data is forgotten: playback stops here, so its last
    /// position is not staged into the next account's outbox.
    void accountEnding();

private:
    void start();
    void stop();

    core::SessionManager& manager_;
};

}  // namespace halo::app
