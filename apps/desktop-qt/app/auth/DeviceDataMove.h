#pragma once

#include "auth/SessionManager.h"
#include "device/AccountMove.h"
#include "downloads/DownloadService.h"

#include <QObject>
#include <QSettings>
#include <QStringList>

namespace halo::app {

/// Moves this PC's data of Halo without an account (records, add-ons,
/// downloads) into the account someone signed in to, then clears it from
/// the PC. It runs once the account is known (its id names the downloads'
/// new partition), and again on every later start until it has gone
/// through: any failure keeps the PC's data untouched, and every step is
/// safe to repeat. Only one move runs at a time, and it stops when another
/// account takes over meanwhile.
///
/// Add-ons the account refused stay on the PC with the profile, so the next
/// start tries them again and Halo without an account still has them; each
/// is named to the person once. GUI thread only.
class DeviceDataMove final : public QObject {
    Q_OBJECT

public:
    /// Everything passed in outlives this object.
    DeviceDataMove(core::SessionManager& session, core::downloads::DownloadService& downloads,
                   QSettings& settings, QObject* parent = nullptr);

signals:
    /// The account received this PC's data: what pages show may have changed.
    void moved();
    /// Add-ons that could not be added to the account, by name; each set is
    /// said once.
    void addonsNotMoved(const QStringList& names);

private:
    void maybeRun();
    void finish(const QList<core::device::AddonMove>& failed);
    void report(const QList<core::device::AddonMove>& failed);

    core::SessionManager& session_;
    core::downloads::DownloadService& downloads_;
    QSettings& settings_;
    bool running_ = false;
    /// Tried once this run; a failure waits for the next start.
    bool tried_ = false;
};

}  // namespace halo::app
