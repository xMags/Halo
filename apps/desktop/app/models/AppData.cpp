#include "models/AppData.h"

#include "addons/TurnedOffAddons.h"

#include <QJsonObject>
#include <QLoggingCategory>
#include <QSet>

#include <utility>

namespace halo::app {

namespace {
Q_LOGGING_CATEGORY(lcData, "halo.data")
}

AppData::AppData(core::SessionManager& manager, QSettings& settings, QObject* parent)
    : QObject(parent),
      library([&manager] { return manager.backend(); }),
      watchStates([&manager] { return manager.backend(); },
                  [this] {
                      return outboxIsOurs() ? outbox.pending() : QList<core::WatchState>{};
                  }),
      addons([&manager] { return manager.backend(); }),
      capabilities([&manager] { return manager.backend(); }),
      settings(settings, [&manager] { return manager.backend(); }),
      metas([&manager] { return manager.backend(); }),
      catalogs([&manager] { return manager.backend(); }),
      outbox(settings),
      manager_(manager) {
    // The add-ons for everyone the viewer took off Home are one of their
    // synced settings; every list of add-ons leaves out those catalogs.
    connect(&this->settings, &core::SyncedSettings::changed, this, [this] {
        const QJsonObject value = this->settings.value();
        addons.setHiddenGlobalCatalogs(core::hiddenGlobalCatalogs(value));
        // Also the account's backend, which asks the viewer's own add-ons itself.
        QSet<QString> off = core::addons::disabledAddonIds(value);
        addons.setTurnedOff(off);
        manager_.setTurnedOffAddons(std::move(off));
    });
    // Announced while the client still works, so playback's last report
    // reaches the account instead of being cleared unsent.
    connect(&manager_, &core::SessionManager::ending, this, &AppData::announceEnding);
    connect(&manager_, &core::SessionManager::stateChanged, this, [this] {
        const core::SessionManager::State previous = std::exchange(last_, manager_.state());
        const auto inUse = [](core::SessionManager::State state) {
            return state == core::SessionManager::State::SignedIn ||
                   state == core::SessionManager::State::Device;
        };
        if (inUse(manager_.state())) {
            // From Halo without an account into an account, or back: nothing
            // one backend loaded may show under the other.
            if (inUse(previous) && previous != manager_.state()) {
                stop(true);
            }
            // Progress kept from before belongs to the restored session. A
            // sign-in from the sign-in page may be another account: progress
            // that names its account waits until this one is known (see
            // `claimOutbox`); progress that names none cannot be told apart
            // and goes.
            if (previous == core::SessionManager::State::SignedOut && outbox.owner().isEmpty()) {
                outbox.clear();
            }
            claimOutbox();
            start();
            return;
        }
        if (manager_.state() == core::SessionManager::State::SignedOut) {
            stop(inUse(previous));
        }
    });
    connect(&manager_, &core::SessionManager::downloadOwnerChanged, this, [this] {
        if (manager_.state() != core::SessionManager::State::SignedIn &&
            manager_.state() != core::SessionManager::State::Device) {
            return;
        }
        claimOutbox();
        reportWatchStates({});
    });
}

void AppData::claimOutbox() {
    const QString account = manager_.downloadOwner();
    if (account.isEmpty()) {
        return;
    }
    const QString owner = outbox.owner();
    if (!owner.isEmpty() && owner != account) {
        outbox.clear();
    }
    outbox.setOwner(account);
}

bool AppData::outboxIsOurs() const {
    const QString owner = outbox.owner();
    return owner.isEmpty() || owner == manager_.downloadOwner();
}

void AppData::start() {
    const auto logged = [](const char* what) {
        return [what](core::Result<std::monostate> done) {
            if (!done) {
                qCInfo(lcData) << what << "could not be read:" << core::describe(done.error());
            }
        };
    };
    addons.refresh(logged("add-ons"));
    library.refresh(logged("library"));
    watchStates.refresh(logged("watch history"));
    settings.load();
    capabilities.refresh();
    // Progress an earlier run left unsent: staged rows go out now.
    reportWatchStates({});
    endingAnnounced_ = false;
}

void AppData::reload() {
    if (manager_.backend() == nullptr) {
        return;
    }
    addons.refresh();
    library.refresh();
    watchStates.refresh();
    settings.load();
    capabilities.refresh();
}

void AppData::announceEnding() {
    if (std::exchange(endingAnnounced_, true)) {
        return;
    }
    emit accountEnding();
}

void AppData::stop(bool sessionEnded) {
    announceEnding();
    addons.reset();
    library.reset();
    watchStates.reset();
    capabilities.reset();
    settings.reset();
    metas.reset();
    catalogs.reset();
    // Unsent progress belongs to the account it was watched under.
    if (sessionEnded) {
        outbox.clear();
    }
}

void AppData::reportWatchStates(const QList<core::WatchState>& states) {
    if (manager_.backend() == nullptr) {
        return;
    }
    // Progress kept for an account not confirmed yet waits for it; what is
    // reported meanwhile waits with it.
    if (!outboxIsOurs()) {
        outbox.stage(states);
        return;
    }
    const quint64 askedAt = watchStates.generation();
    static_cast<void>(
        outbox.report([this] { return manager_.backend(); }, states,
                      [this, askedAt](core::Result<std::optional<QList<core::WatchState>>> answer) {
                          if (answer && answer->has_value()) {
                              watchStates.adopt(std::move(**answer), askedAt);
                          }
                      }));
    // What is on its way shows at once: the answer may be long in coming,
    // or never come (offline).
    watchStates.showPending();
}

}  // namespace halo::app
