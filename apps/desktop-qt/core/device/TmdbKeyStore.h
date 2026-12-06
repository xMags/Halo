#pragma once

#include "async/Reply.h"
#include "people/TmdbClient.h"
#include "secrets/SecretStore.h"

#include <QObject>
#include <QString>

#include <memory>
#include <optional>

namespace halo::core::device {

/// The viewer's own TMDB key, for people search and IMDb/TVDB links without
/// an account. It lives in the system credential store, stays on this PC (it
/// never moves into an account) and is never shown again once saved: the app
/// keeps it in memory only to hand it to the device backend, which sends it
/// to TMDB and nowhere else.
///
/// Changes are applied in memory at once and written in the order they were
/// made, so a refusal that lands while the key is being replaced cannot
/// write the old key back. GUI thread only.
class TmdbKeyStore final : public QObject {
    Q_OBJECT

public:
    /// What pages may know about the key.
    enum class Status {
        /// The first read has not answered yet.
        Loading,
        None,
        Working,
        /// TMDB answered 401 for it since it was saved: the features stay off
        /// until it is replaced.
        Refused,
    };

    explicit TmdbKeyStore(std::shared_ptr<SecretStore> secrets, QObject* parent = nullptr);

    /// Reads the saved key. Call once at start.
    void load();

    [[nodiscard]] Status status() const noexcept { return status_; }
    /// The key while TMDB still takes it.
    [[nodiscard]] std::optional<people::TmdbCredential> usable() const;

    /// Saves a pasted key. Refused (with nothing changed) when it has neither
    /// shape of a TMDB credential.
    void save(const QString& pasted, Reply<std::monostate> reply);
    void remove(Reply<std::monostate> reply);
    /// TMDB refused `credential`: kept, marked, until another is saved.
    void markRefused(const people::TmdbCredential& credential);

signals:
    void changed();

private:
    void persist(Reply<std::monostate> reply);

    std::shared_ptr<SecretStore> secrets_;
    std::optional<people::TmdbCredential> credential_;
    bool refused_ = false;
    Status status_ = Status::Loading;
    /// Bumped by every change, so the first read cannot undo one made before
    /// it answered.
    quint64 changes_ = 0;
};

}  // namespace halo::core::device
