#include "device/AccountMove.h"

#include "auth/DefaultAddons.h"

#include <QSet>
#include <QTimer>

#include <memory>
#include <utility>

namespace halo::core::device {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

template <typename T>
QList<QList<T>> chunked(const QList<T>& items) {
    QList<QList<T>> chunks;
    for (qsizetype start = 0; start < items.size(); start += kMoveChunkSize) {
        chunks.append(items.mid(start, kMoveChunkSize));
    }
    return chunks;
}

QStringList ownUrls(const QList<AddonEntry>& addons) {
    QStringList urls;
    for (const AddonEntry& addon : addons) {
        if (addon.transportUrl.has_value()) {
            urls.append(*addon.transportUrl);
        }
    }
    return urls;
}

/// One move across its asynchronous steps. Each step holds the run, and the
/// account is asked for only while `stillCurrent` says it is the same one.
struct Run : std::enable_shared_from_this<Run> {
    HaloClient* account = nullptr;
    std::function<bool()> stillCurrent;
    Reply<MoveResult> reply;
    QList<QList<LibraryItem>> library;
    QList<QList<WatchState>> history;
    SettingsPayload deviceSettings;
    QList<AddonEntry> deviceAddons;
    QList<AddonMove> moves;
    QStringList own;
    MoveResult result;

    void fail(Error error) { reply(std::unexpected(std::move(error))); }

    /// Whether the move may go on; answers the caller when it may not.
    bool goOn() {
        if (stillCurrent && !stillCurrent()) {
            fail(Error{ErrorKind::Cancelled, u"the account changed during the move"_s});
            return false;
        }
        return true;
    }

    void sendLibrary() {
        if (!goOn()) {
            return;
        }
        if (library.isEmpty()) {
            sendHistory();
            return;
        }
        const QList<LibraryItem> chunk = library.takeFirst();
        static_cast<void>(account->putLibrary(
            chunk, [self = shared_from_this()](Result<QList<LibraryItem>> sent) {
                if (!sent) {
                    self->fail(sent.error());
                    return;
                }
                self->sendLibrary();
            }));
    }

    void sendHistory() {
        if (!goOn()) {
            return;
        }
        if (history.isEmpty()) {
            sendSettings();
            return;
        }
        const QList<WatchState> chunk = history.takeFirst();
        static_cast<void>(account->putWatchStates(
            chunk, [self = shared_from_this()](Result<QList<WatchState>> sent) {
                if (!sent) {
                    self->fail(sent.error());
                    return;
                }
                self->sendHistory();
            }));
    }

    void sendSettings() {
        if (!goOn()) {
            return;
        }
        static_cast<void>(account->getSettings([self = shared_from_this()](Result<SettingsPayload> theirs) {
            if (!theirs) {
                self->fail(theirs.error());
                return;
            }
            if (!shouldMoveSettings(self->deviceSettings, *theirs)) {
                self->readAccountAddons();
                return;
            }
            if (!self->goOn()) {
                return;
            }
            static_cast<void>(self->account->putSettings(
                self->deviceSettings.value, self->deviceSettings.updatedAt,
                [self](Result<SettingsPayload> sent) {
                    if (!sent) {
                        self->fail(sent.error());
                        return;
                    }
                    self->readAccountAddons();
                }));
        }));
    }

    void readAccountAddons() {
        if (!goOn()) {
            return;
        }
        static_cast<void>(account->getAddons([self = shared_from_this()](Result<AddonsResponse> theirs) {
            if (!theirs) {
                self->fail(theirs.error());
                return;
            }
            self->own = ownUrls(theirs->user);
            self->moves = addonsToMove(self->deviceAddons, theirs->user);
            self->sendAddon();
        }));
    }

    /// One at a time: the account installs a list all or nothing, so adding
    /// them together would let one dead add-on refuse every other.
    void sendAddon() {
        if (!goOn()) {
            return;
        }
        if (moves.isEmpty()) {
            reply(std::move(result));
            return;
        }
        const AddonMove move = moves.takeFirst();
        QStringList wanted = own;
        wanted.append(move.transportUrl);
        static_cast<void>(account->putAddons(
            wanted, [self = shared_from_this(), move](Result<QList<AddonEntry>> installed) {
                if (!installed) {
                    if (installed.error().kind == ErrorKind::ServerStatus &&
                        installed.error().status == 400) {
                        self->result.failedAddons.append(move);
                        self->sendAddon();
                        return;
                    }
                    self->fail(installed.error());
                    return;
                }
                self->own = ownUrls(*installed);
                QString addedId;
                for (const AddonEntry& entry : *installed) {
                    if (entry.transportUrl == move.transportUrl) {
                        addedId = entry.id;
                    }
                }
                if (!move.hideCatalogs || addedId.isEmpty()) {
                    self->sendAddon();
                    return;
                }
                if (!self->goOn()) {
                    return;
                }
                static_cast<void>(self->account->patchAddon(
                    addedId, true, [self](Result<std::monostate> hidden) {
                        if (!hidden) {
                            self->fail(hidden.error());
                            return;
                        }
                        self->sendAddon();
                    }));
            }));
    }
};

}  // namespace

QList<AddonMove> addonsToMove(const QList<AddonEntry>& device, const QList<AddonEntry>& accountOwn) {
    const QStringList builtIn = defaultAddonUrls();
    const QSet<QString> present = [&accountOwn] {
        QSet<QString> urls;
        for (const AddonEntry& addon : accountOwn) {
            if (addon.transportUrl.has_value()) {
                urls.insert(*addon.transportUrl);
            }
        }
        return urls;
    }();
    QList<AddonMove> moves;
    for (const AddonEntry& addon : device) {
        if (!addon.transportUrl.has_value()) {
            continue;
        }
        const QString& url = *addon.transportUrl;
        if (url.isEmpty() || builtIn.contains(url) || present.contains(url)) {
            continue;
        }
        moves.append(AddonMove{url, addon.manifest.value(u"name"_s).toString(), addon.hideCatalogs});
    }
    return moves;
}

bool shouldMoveSettings(const SettingsPayload& device, const SettingsPayload& account) {
    return account.updatedAt == 0 && device.updatedAt > 0;
}

void moveRecordsIntoAccount(const DeviceBackend& device, HaloClient& account,
                            std::function<bool()> stillCurrent, Reply<MoveResult> reply) {
    auto run = std::make_shared<Run>();
    run->account = &account;
    run->stillCurrent = std::move(stillCurrent);
    run->reply = std::move(reply);

    const Result<QList<LibraryItem>> library = device.storedLibrary();
    const Result<QList<WatchState>> history = device.storedWatchStates();
    const Result<SettingsPayload> settings = device.storedSettings();
    const Result<QList<AddonEntry>> addons = device.storedAddons();
    for (const Error* error : {library ? nullptr : &library.error(), history ? nullptr : &history.error(),
                               settings ? nullptr : &settings.error(), addons ? nullptr : &addons.error()}) {
        if (error != nullptr) {
            QTimer::singleShot(0, [run, failure = *error] { run->fail(failure); });
            return;
        }
    }
    run->library = chunked(*library);
    run->history = chunked(*history);
    run->deviceSettings = *settings;
    run->deviceAddons = *addons;
    // Started from the event loop, as every answer arrives.
    QTimer::singleShot(0, [run] { run->sendLibrary(); });
}

}  // namespace halo::core::device
