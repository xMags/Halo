#include "models/AppData.h"

#include <QLoggingCategory>

#include <utility>

namespace halo::app {

namespace {
Q_LOGGING_CATEGORY(lcData, "halo.data")
}

AppData::AppData(core::SessionManager& manager, QSettings& settings, QObject* parent)
    : QObject(parent),
      library([&manager] { return manager.client(); }),
      watchStates([&manager] { return manager.client(); }),
      addons([&manager] { return manager.client(); }),
      capabilities([&manager] { return manager.client(); }),
      settings(settings, [&manager] { return manager.client(); }),
      metas([&manager] { return manager.client(); }),
      catalogs([&manager] { return manager.client(); }),
      outbox(settings),
      manager_(manager) {
    // Announced while the client still works, so playback's last report
    // reaches the account instead of being cleared unsent.
    connect(&manager_, &core::SessionManager::ending, this, &AppData::announceEnding);
    connect(&manager_, &core::SessionManager::stateChanged, this, [this] {
        const core::SessionManager::State previous = std::exchange(last_, manager_.state());
        switch (manager_.state()) {
        case core::SessionManager::State::SignedIn:
            // Progress kept from before belongs to the restored session. A
            // sign-in from the sign-in page may be another account, which
            // must not receive it.
            if (previous == core::SessionManager::State::SignedOut) {
                outbox.clear();
            }
            start();
            break;
        case core::SessionManager::State::SignedOut:
            stop(previous == core::SessionManager::State::SignedIn);
            break;
        case core::SessionManager::State::Starting:
            break;
        }
    });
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
    if (manager_.client() == nullptr) {
        return;
    }
    const quint64 askedAt = watchStates.generation();
    static_cast<void>(
        outbox.report([this] { return manager_.client(); }, states,
                      [this, askedAt](core::Result<std::optional<QList<core::WatchState>>> answer) {
                          if (answer && answer->has_value()) {
                              watchStates.adopt(std::move(**answer), askedAt);
                          }
                      }));
}

}  // namespace halo::app
