#include "auth/DeviceDataMove.h"

#include "device/AccountMove.h"

#include <QCryptographicHash>
#include <QLoggingCategory>
#include <QPointer>

#include <utility>

namespace halo::app {

namespace {

Q_LOGGING_CATEGORY(lcMove, "halo.device.move")

using Qt::Literals::StringLiterals::operator""_s;

/// The add-ons already named as not moved, by a hash of their URL (a URL
/// can carry a key, and settings are kept in the clear). Only spares a
/// repeat of the message on later starts; losing it costs one more message.
const QString kReportedKey = u"device/unmovedAddonsReported"_s;

QString fingerprintOf(const QString& url) {
    return QString::fromLatin1(
        QCryptographicHash::hash(url.toUtf8(), QCryptographicHash::Sha256).toHex());
}

}  // namespace

DeviceDataMove::DeviceDataMove(core::SessionManager& session,
                               core::downloads::DownloadService& downloads, QSettings& settings,
                               QObject* parent)
    : QObject(parent), session_(session), downloads_(downloads), settings_(settings) {
    connect(&session_, &core::SessionManager::stateChanged, this, [this] {
        if (session_.state() != core::SessionManager::State::SignedIn) {
            // A new account gets its own try.
            tried_ = false;
        }
        maybeRun();
    });
    connect(&session_, &core::SessionManager::downloadOwnerChanged, this, &DeviceDataMove::maybeRun);
}

void DeviceDataMove::maybeRun() {
    core::device::DeviceMode* const device = session_.device();
    core::HaloClient* const account = session_.client();
    if (running_ || tried_ || session_.state() != core::SessionManager::State::SignedIn ||
        device == nullptr || account == nullptr || device->backend() == nullptr ||
        !device->hasProfile()) {
        return;
    }
    // The account's partition is named once the server has said who is
    // signed in; the downloads cannot move before.
    if (session_.downloadOwner().isEmpty()) {
        return;
    }
    running_ = true;
    tried_ = true;
    QPointer<DeviceDataMove> self(this);
    // The account the move started for: if someone signs out (or another
    // person signs in) meanwhile, the rest must not go to the next account.
    const auto stillCurrent = [self, account] {
        return self != nullptr && self->session_.client() == account &&
               self->session_.state() == core::SessionManager::State::SignedIn;
    };
    core::device::moveRecordsIntoAccount(
        *device->backend(), *account, stillCurrent,
        [self, stillCurrent](core::Result<core::device::MoveResult> result) {
            if (self == nullptr) {
                return;
            }
            self->running_ = false;
            if (!result) {
                // The PC keeps its data; the next start tries again.
                qCWarning(lcMove) << "the data of Halo without an account did not move:"
                                  << core::describe(result.error());
                return;
            }
            if (!stillCurrent()) {
                return;
            }
            self->finish(result->failedAddons);
        });
}

void DeviceDataMove::finish(const QList<core::device::AddonMove>& failed) {
    core::device::DeviceMode* const device = session_.device();
    if (device == nullptr) {
        return;
    }
    // Downloads change owner before anything is removed: until then the PC
    // keeps the only copy.
    downloads_.adoptAccount(device->downloadOwner(), session_.downloadOwner());
    if (failed.isEmpty()) {
        device->forget();
        settings_.remove(kReportedKey);
        emit moved();
        return;
    }
    // The add-on list shrinks to the ones not moved before anything else is
    // removed; a move cut short here simply runs again. The list holds no
    // built-ins now, and Halo without an account tops them up when it opens.
    QStringList kept;
    for (const core::device::AddonMove& move : failed) {
        kept.append(move.transportUrl);
    }
    QPointer<DeviceDataMove> self(this);
    static_cast<void>(device->backend()->putAddons(
        kept, [self, failed](core::Result<QList<core::AddonEntry>> narrowed) {
            if (self == nullptr) {
                return;
            }
            core::device::DeviceMode* const device = self->session_.device();
            if (!narrowed || device == nullptr) {
                if (!narrowed) {
                    qCWarning(lcMove) << "the add-ons not moved could not be kept apart:"
                                      << core::describe(narrowed.error());
                }
                return;
            }
            device->clearMovedRecords();
            emit self->moved();
            self->report(failed);
        }));
}

void DeviceDataMove::report(const QList<core::device::AddonMove>& failed) {
    const QStringList reported = settings_.value(kReportedKey).toStringList();
    QStringList kept;
    QStringList fresh;
    for (const core::device::AddonMove& move : failed) {
        const QString fingerprint = fingerprintOf(move.transportUrl);
        kept.append(fingerprint);
        if (!reported.contains(fingerprint)) {
            fresh.append(move.name.isEmpty() ? tr("An add-on") : move.name);
        }
    }
    // Only the ones still kept are remembered, so one that moved and comes
    // back is named again.
    settings_.setValue(kReportedKey, kept);
    if (!fresh.isEmpty()) {
        emit addonsNotMoved(fresh);
    }
}

}  // namespace halo::app
