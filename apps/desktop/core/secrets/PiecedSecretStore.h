#pragma once

#include "secrets/SecretStore.h"

#include <QByteArray>
#include <QHash>
#include <QString>

#include <deque>
#include <functional>
#include <memory>

namespace halo::core {

/// Keeps a value too large for one entry of the system store across several.
/// Windows' credential store holds at most 2560 bytes an entry, and an OIDC
/// session (two tokens and a refresh token) can be larger, so it would never
/// be saved and the person would sign in at every launch.
///
/// A value that fits one piece is stored as it is, so entries written before
/// this existed read back unchanged. A larger one is cut into pieces stored
/// under `<key>#<tag>.<n>`, and the entry under `key` holds only a header
/// naming the pieces' count and their SHA-256 (`<tag>` is its start). The
/// pieces of a new value go down first and its header last, and the pieces
/// of the value it replaced are removed after that, so an interrupted write
/// leaves the previous value readable. Pieces that do not add up to the
/// header's hash read as a storage error, never as a different value.
///
/// Each of these takes several steps of the inner store, so the requests for
/// one key are taken one at a time, in the order they were made: a write
/// still under way when the value is removed (a token refresh at sign-out)
/// finishes before the removal starts, and cannot bring the value back.
///
/// Callbacks run as the inner store's do. GUI thread only.
class PiecedSecretStore final : public SecretStore {
public:
    /// The most one piece holds: Windows' 2560-byte limit, with room to spare.
    static constexpr qsizetype kDefaultPieceBytes = 2048;
    /// A header naming more pieces than this is not one of ours.
    static constexpr int kMaximumPieces = 64;

    /// `pieceBytes` is the most one entry of `inner` is given.
    explicit PiecedSecretStore(std::shared_ptr<SecretStore> inner,
                               qsizetype pieceBytes = kDefaultPieceBytes);

    [[nodiscard]] bool persistent() const override { return inner_->persistent(); }
    void read(const QString& key, Reply<std::optional<QByteArray>> reply) override;
    void write(const QString& key, const QByteArray& value, Reply<std::monostate> reply) override;
    void remove(const QString& key, Reply<std::monostate> reply) override;

    /// One request: it calls `done` once it has answered.
    using Turn = std::function<void(std::function<void()> done)>;

    /// The requests waiting for each key; the first is the one under way.
    struct Lines {
        QHash<QString, std::deque<Turn>> waiting;
    };

private:
    /// Runs `turn` once every earlier request for `key` has answered.
    void inTurn(const QString& key, Turn turn);

    /// The requests themselves, run in turn.
    static void readNow(const std::shared_ptr<SecretStore>& inner, const QString& key,
                        Reply<std::optional<QByteArray>> reply);
    static void writeNow(const std::shared_ptr<SecretStore>& inner, const QString& key,
                         const QByteArray& value, qsizetype pieceBytes,
                         Reply<std::monostate> reply);
    static void removeNow(const std::shared_ptr<SecretStore>& inner, const QString& key,
                          Reply<std::monostate> reply);

    std::shared_ptr<SecretStore> inner_;
    qsizetype pieceBytes_;
    /// Shared with the requests under way, which may answer after the store
    /// is gone.
    std::shared_ptr<Lines> lines_ = std::make_shared<Lines>();
};

}  // namespace halo::core
