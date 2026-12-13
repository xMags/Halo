#pragma once

#include "async/Reply.h"
#include "device/DeviceBackend.h"
#include "device/DeviceStore.h"
#include "downloads/DataProtector.h"
#include "net/HttpTransport.h"
#include "people/TmdbClient.h"

#include <QObject>
#include <QString>

#include <functional>
#include <memory>
#include <optional>

namespace halo::core::device {

/// Halo used without an account on this PC: its documents, the backend that
/// answers from them, and the profile that says the mode is in use.
///
/// The profile is made the first time someone continues without an account
/// and stays until the data has moved into an account. Its id names the
/// downloads made in this mode (a partition no account's can collide with,
/// since "device" is never a server's address). GUI thread only.
class DeviceMode final : public QObject {
    Q_OBJECT

public:
    struct Options {
        /// Where the documents live (the app's local data folder, which
        /// survives what a web view's profile does not).
        QString directory;
        /// Seals the add-on list; outlives this object. May be null.
        const downloads::DataProtector* protector = nullptr;
        std::shared_ptr<HttpTransport> transport;
        std::function<std::optional<people::TmdbCredential>()> tmdbCredential;
        std::function<void(const people::TmdbCredential&)> onTmdbRefused;
        /// Unix milliseconds; defaults to the system clock.
        std::function<qint64()> now;
    };

    explicit DeviceMode(Options options, QObject* parent = nullptr);
    ~DeviceMode() override;

    /// Reads the saved documents. Answers whether a profile is there: Halo
    /// was used here without an account and its data has not all moved.
    void open(Reply<bool> reply);
    [[nodiscard]] bool hasProfile() const;

    /// Makes the profile when there is none, then tops up the built-in
    /// add-ons. Needs `open` to have answered.
    void start(Reply<std::monostate> reply);

    /// Adds any built-in add-on the list lacks (a first start may have had
    /// no network, and a newer version may add one). Best effort: a failure
    /// leaves the list as it was and the next start tries again.
    void topUpAddons(Reply<std::monostate> reply);

    /// Answers for the pages; null until `open` has answered.
    [[nodiscard]] DeviceBackend* backend() noexcept { return backend_.get(); }
    [[nodiscard]] DeviceStore& store() noexcept { return store_; }

    /// The partition of downloads made without an account; empty without a
    /// profile.
    [[nodiscard]] QString downloadOwner() const;

    /// Removes the library, watch history and settings once they live in an
    /// account, keeping the profile and the add-on list: some add-ons did
    /// not move, and this PC holds the only copy of them.
    void clearMovedRecords();
    /// Removes the profile and every document, once all of it lives in an account.
    void forget();

signals:
    void profileChanged();

private:
    [[nodiscard]] QString profileId() const;

    DeviceStore store_;
    std::unique_ptr<DeviceBackend> backend_;
    std::shared_ptr<HttpTransport> transport_;
    std::function<std::optional<people::TmdbCredential>()> tmdbCredential_;
    std::function<void(const people::TmdbCredential&)> onTmdbRefused_;
    std::function<qint64()> now_;
};

}  // namespace halo::core::device
