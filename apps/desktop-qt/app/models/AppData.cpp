#include "models/AppData.h"

#include <QLoggingCategory>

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
    connect(&manager_, &core::SessionManager::stateChanged, this, [this] {
        switch (manager_.state()) {
        case core::SessionManager::State::SignedIn:
            start();
            break;
        case core::SessionManager::State::SignedOut:
            stop();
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
}

void AppData::stop() {
    emit accountEnding();
    addons.reset();
    library.reset();
    watchStates.reset();
    capabilities.reset();
    settings.reset();
    metas.reset();
    catalogs.reset();
    // Unsent progress belongs to the account it was watched under.
    outbox.clear();
}

void AppData::reportWatchStates(const QList<core::WatchState>& states) {
    core::HaloClient* const current = manager_.client();
    if (current == nullptr) {
        return;
    }
    const quint64 askedAt = watchStates.generation();
    static_cast<void>(
        outbox.report(*current, states,
                      [this, askedAt](core::Result<std::optional<QList<core::WatchState>>> answer) {
                          if (answer && answer->has_value()) {
                              watchStates.adopt(std::move(**answer), askedAt);
                          }
                      }));
}

}  // namespace halo::app
